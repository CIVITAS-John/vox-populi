// srv_extra_roads.h - RoadLayout's producer in server.exe (epic 0454, package X3, ticket 4934 as FixRoadLayout; ticket 4940:
// the all-connections layout, RoadStyleFor; docs/extras/roads.md 4b, 4g).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The farm producer's pattern (server/src/render/srv_farmfields.h): from the feed's plot table (the active team's revealed
// route, its route state and the pillaged bit) it keeps the load's route bands (c5r::extras::roads::MapIn), lays out the
// roads and railroads with the product style (variant (e) of round 2, D212: ProductRoadStyle) on a worker thread whenever a
// band changes, and joins them to the decal tap's set (composeRoadSet: the tap's route curves dropped, ours added).
// takeDecalChanges() hands the decals that changed (roadChange) as one RoadsChange in its own generation band.
// The trees' cut (MC #7664): our pieces' footprint (RoadFootprint, bit 0x02, the EXE's route bit, trees.md 14.1) and a mask
// of the EXE's own route cells to clear (StockRouteClear: the tap's route-curve triangles widened to the EXE's band, on
// plots with no improvement and no city), which the scene publishes through CutOverlaySlot (srv_cut_tap.h).
// Every call on the render thread but the worker's jobs: the production with its footprint, the clear mask, the rubble read
// and (ticket 4934 W1, extras.md X3.9a) the compose; unthreaded (the player, tests) every step runs in the calling thread.
// Failures in play are LOUD (the first 20, then every 100th), counted, never fatal: a refused production keeps the roads in
// force; a refused compose hands on the tap's set.
// Display only: it reads the feed's plot table and the tap's set, never the DLL.
#pragma once
#include "srv_extras.h"
#include "feed/srv_feed.h"
#include "../../../render/src/extras/c5r/extras/roads.h"   // c5r::extras::roads (render/src/extras: no include path)
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

namespace srvextras {

namespace roadsx = c5r::extras::roads;

// The product style (D212, MC #7621, 2026-11-20: the maintainer picked round 2's variant (e)): straight from plot centre
// to plot centre, turns as short fillets of radius 22, branches merging into the through-line with curves of legs 22.
roadsx::LayoutOptions ProductRoadStyle();
// Ticket 4940: the style of a layout choice (RoadLayoutChoice, srv_extras.h): layout 1 = ProductRoadStyle() (junction and
// jitter not used); layout 2 = the same with every neighbouring pair joined (Connect::All), the centre treatment
// `junction` (roads::Junction: 0 through, 1 cross, 2 ring, 3 rosette; from 4 links, cities stay hubs) and the pass points
// moved by `jitter` (LayoutOptions::lineJitter, 0..7). A value out of range is clamped (the parsers refuse it first).
roadsx::LayoutOptions RoadStyleFor(const RoadLayoutChoice& c);
// Ticket 0807 (MC #19459): a city connection's look (RoadLayoutChoice::roadConn / railConn, RoadConnectionLook /
// RailConnectionLook): 0 1x (stock's connection band), 1 1.25x, 2 1.5x, 3 1.75x, 4 two lanes at 1x, 5 two lanes at 1.5x,
// 6 two lanes at 1.75x; ticket 5853 (fork #119): 7 two lanes each as wide as 5's with 4's gap (outer edges at 1.4x, each
// lane's half width 3/7 and its centre 4/7 of that); a value outside 0..7 clamped. RoadStyleFor puts it into
// LayoutOptions::connectionWidth / connectionLanes / connectionLaneHalf / connectionLaneCentre under either layout; the
// three-value form leaves out the lanes' shape.
void ConnectionLookOf(int value, float& width, bool& lanes, float& laneHalf, float& laneCentre);
void ConnectionLookOf(int value, float& width, bool& lanes);
// "layout 2 (all connections), junction cross, jitter 3" / "layout 1 (tidy, variant (e))": the producer's start line.
std::string RoadLayoutChoiceText(const RoadLayoutChoice& c);

// The route bands of a plot table (width x height records, index y * width + x): bandFromFeed(route, routeState, flags) on
// the plots the active team has revealed (fow bit 0), every other plot none; the city mark from flags bit 4 (never set by
// the feed today, srv_feed.h). A table in which no plot has fow bit 0 (no active team: headless) takes every plot. Ticket
// 5146: a plot with flags bit 5 (kPlotFlagConnectionAnyOwner: [Extras] RoadConnectionAnyOwner was in effect when the
// feed captured it) and band road / railroad takes the connection band (kBandRoadTrade / kBandRailTrade). False:
// a table whose size is not width x height, or a size above kMaxPlotsPerAxis.
bool RoadMapFromTable(const std::vector<SrvFeed::PlotRecord>& rec, uint32_t width, uint32_t height, bool wrapX,
                      roadsx::MapIn& out);
// Ticket 5851 (fork #103): RoadMapFromTable's last step: PlotIn::lake on the route plots of `out` (made from `rec`, the same
// size): bit d where the neighbour in direction d lies in a lake, a body of water plots (plotType 3, joined over hex edges,
// fog not read) of fewer than kMinWaterSizeForOcean plots, as the DLL's CvLandmass::isLake.
void MarkLakeShores(const std::vector<SrvFeed::PlotRecord>& rec, roadsx::MapIn& out);
const int kMinWaterSizeForOcean = 10;   // Defines MIN_WATER_SIZE_FOR_OCEAN (GlobalDefines.xml; VP 5.5.1 keeps it)

// render_roadlayout_state: "rl1 W H WRAP N i:band:city ..." (the N route plots, ascending index). Parse refuses another
// form, a size out of range, an index outside the map or out of order, a band outside 0 .. 6.
std::string RoadSpanText(const roadsx::MapIn& m);
bool ParseRoadSpanText(const std::string& text, roadsx::MapIn& out, std::string& why);
const char* const kRoadStateForm = "rl1 ";

// The EXE's route cells to clear (MC #7664, option (A)): every cut cell whose sample point (2 col, 2 row) lies within `band`
// iso samples of a triangle of the tap's route-curve records (isTapRouteCurve), on a plot with no improvement and no city.
// bitsAt gives kRoadFootprintBit there, 0 elsewhere (the reader clears those bits of the EXE's grid).
class StockRouteClear : public c5r::forest::CutSource
{
public:
	// plots: the table the band rule uses (improvement < 0 and no city bit = bare); the world rectangle of the tap's set.
	// marginLeft (ticket 5850): the field's margin columns left of the map (c5r::heightfield::marginLeft of its wrap).
	c5r::Status build(const c5r::decal::DecalSet& tap, const std::vector<SrvFeed::PlotRecord>& plots, uint32_t mapW, uint32_t mapH,
	                  float band, uint32_t marginLeft = 0);
	void setFrame(float ox, float oy) { m_ox = ox; m_oy = oy; }
	uint8_t bitsAt(float worldX, float worldY) const override;
	bool cell(int32_t col, int32_t row) const;
	uint64_t generation() const override { return m_generation; }
	void setGeneration(uint64_t g) { m_generation = g; }
	uint32_t width() const { return m_w; }
	uint32_t height() const { return m_h; }
	uint64_t cellsCleared = 0;      // cells marked to clear
	uint64_t cellsKept = 0;         // cells under a route curve left as they are: an improvement or a city on the plot
	uint32_t routeCurves = 0;       // the tap's route-curve records rasterised
	uint32_t plotsCleared = 0, plotsKept = 0;   // distinct plots with cleared / kept cells

private:
	uint32_t m_w = 0, m_h = 0, m_wpr = 0;
	float m_ox = 0, m_oy = 0;
	std::vector<uint64_t> m_bits;
	uint64_t m_generation = 0;
};

// The plot whose hexagon holds a sample point (the nearest plot centre in the iso frame), -1 off the map. Exposed for tests.
// marginLeft (ticket 5850): the field's margin columns left of the map (2 on a map that does not wrap, 0 on one that wraps):
// plot x lies in field column x + marginLeft.
int32_t PlotAtSample(float sx, float sy, uint32_t mapW, uint32_t mapH, uint32_t marginLeft = 0);
// Ticket 5850: the margin columns left of a mapW-wide map in a field whose world rectangle is worldRect (0, 0, samples - 1):
// 2 when the map does not wrap and the field is 64 (mapW + 4) samples wide (the EXE's grid rule, fog-of-war.md 15.2),
// else 0 (a map that wraps; no field yet; a field of another width, as the unit tests' synthetic worlds).
uint32_t FieldMarginLeft(const float worldRect[4], bool haveWorld, bool wrapX, uint32_t mapW);

// Ticket 0808: the bridge placer of one production (BridgePlacer, srv_extras.h): roadsx::fitBridgeMesh of the draw's vertex
// buffer, then roadsx::placeBridge on the production's map, network and style in the field's frame (ox, oy).
class RoadBridgePlacer : public BridgePlacer
{
public:
	RoadBridgePlacer(const roadsx::MapIn& m, const roadsx::Network& n, const roadsx::LayoutOptions& o, float ox, float oy, uint64_t gen)
	    : m_in(m), m_net(n), m_style(o), m_ox(ox), m_oy(oy), m_gen(gen)
	{
	}
	BridgePlaceResult place(const float rowsIn[16], const uint8_t* vb, size_t bytes, uint32_t stride) const override;
	uint64_t generation() const override { return m_gen; }
	const roadsx::MapIn& input() const { return m_in; }
	const roadsx::Network& network() const { return m_net; }
	float ox() const { return m_ox; }
	float oy() const { return m_oy; }

private:
	roadsx::MapIn m_in;
	roadsx::Network m_net;
	roadsx::LayoutOptions m_style;
	float m_ox, m_oy;
	uint64_t m_gen;
};

class RoadLayoutProducer : public SceneRoads
{
public:
	RoadLayoutProducer();
	~RoadLayoutProducer() override;   // stops and joins the worker
	RoadLayoutProducer(const RoadLayoutProducer&) = delete;
	RoadLayoutProducer& operator=(const RoadLayoutProducer&) = delete;

	void setLog(ExtrasLogFn log, void* ctx) override
	{
		m_log = log;
		m_logCtx = ctx;
	}
	void setOptions(const SceneRoadsOptions& o) override { m_opt = o; }
	// tests (the product: RoadStyleFor(the choice in RoadLayoutChoiceSlot() when the producer was made), ticket 4940)
	void setStyle(const roadsx::LayoutOptions& s) { m_style = s; m_dirty = true; }
	const roadsx::LayoutOptions& style() const { return m_style; }
	const RoadLayoutChoice& choice() const { return m_choice; }
	void setTable(RoadsTableFn fn) override { m_table = fn; }
	void loadRubbleFrom(RoadsFileFn read) override;   // ticket 0979
	bool rubblePending() const { return m_rubblePending; }
	void setWorld(const float worldRect[4], uint32_t loadSeq, bool wrapX, float cutOx, float cutOy) override;
	bool onBatch(const SrvFeed::Batch& b) override;
	bool refresh() override;
	bool settle(double ms) override;
	bool busy() const;
	std::shared_ptr<const c5r::decal::DecalSet> composeDecals(const std::shared_ptr<const c5r::decal::DecalSet>& tap) override;
	bool composeReady(const std::shared_ptr<const c5r::decal::DecalSet>& tap) override;   // ticket 4934 W1 (srv_extras.h)
	bool takeDecalChanges(std::vector<RoadsChange>& out) override;
	std::shared_ptr<const c5r::forest::CutSource> footprint() const override { return m_footprint; }
	std::shared_ptr<const c5r::forest::CutSource> stockClear() const override { return m_clear; }
	uint64_t cutVersion() const override { return m_cutVersion; }
	uint64_t version() const override { return m_decalsVersion; }
	bool spanState(std::string& text, std::string& why) const override;
	bool restoreSpanInput(const std::string& text, std::string& why) override;
	void totalsLine(char* out, size_t n) const override;

	const roadsx::MapIn& input() const { return m_in; }
	const roadsx::RoadDecals& decals() const { return *m_decals; }
	bool haveDecals() const { return m_haveDecals; }
	const StockRouteClear* clearMask() const { return m_clear.get(); }
	// ticket 0808: the bridge placer this producer published (null: none in the slot from it)
	std::shared_ptr<const RoadBridgePlacer> bridgePlacer() const { return m_bridges; }
	int64_t bridgePlacers = 0;

	// totals
	int64_t loads = 0, rereads = 0, plotChanges = 0, overflows = 0, tableErrors = 0, productions = 0, productionErrors = 0;
	int64_t composes = 0, composeCached = 0, composesBeforeFirst = 0, composeErrors = 0, decalChangesMade = 0, staleResults = 0, clearBuilds = 0;
	int64_t clearErrors = 0, footprints = 0, footprintErrors = 0;
	double lastProduceMs = 0, lastComposeMs = 0, lastClearMs = 0, lastFootprintMs = 0;
	// ticket 4934 W1 (extras.md X3.9a), threaded only: composes queued on the worker, their results taken, dropped as stale
	// (another tap set, road version or load asked for meanwhile), composed on the calling thread after composeHoldMs
	// (fallbacks); holds = the times composeReady said false at least once for a pair; per hold its polls (refresh() calls,
	// one a loop iteration) and ms until the set was in
	int64_t composeJobs = 0, composeTaken = 0, composeStale = 0, composeFallbacks = 0, composeHolds = 0;
	int64_t lastHoldPolls = 0, holdPollsMax = 0, holdPollsSum = 0;
	double lastHoldMs = 0, holdMsMax = 0;
	uint32_t lastRoutePlots = 0, lastRejected = 0;
	// ticket 0892: plots whose pillaged state the latch held at the last table read (FixPillageAtOnce 0 only)
	uint32_t pillageHeld = 0;
	// ticket 0979: the albedo reads for the rubble silhouettes (loadRubbleFrom), the failed ones, the last one's time
	int64_t rubbleLoads = 0, rubbleErrors = 0;
	double lastRubbleMs = 0;
	// ticket 4936 (RoadClearance): posts taken from the slot, footprint jobs run, footprints kept (the table in force), plots
	// whose footprints were dropped because the feed's improvement or resource on them changed, posts not kept (a bad post,
	// off the map, past the store's bound), the tap frames the layer saw while armed; the last production's rule figures
	int64_t clearPosts = 0, clearJobs = 0, clearDropPlots = 0, clearBadPosts = 0, clearOverflow = 0, clearRelays = 0;
	// ticket 4936 (the live smoke of 2026-12-01): an animal's footprint is the hull of its first kSkinnedPoses poses on a
	// plot; later poses change nothing (before, every pose grew the hull and asked for a re-lay, about every 70 ms)
	static const uint32_t kSkinnedPoses = 4;
	static constexpr double kClearLineMs = 10000.0;
	// ticket 4936: the one "no model tap frame" line comes only when no tap frame has come this long after the load's
	// roads were first in force (the live smoke: the first frame came 6 s after them); tests set 0
	double clearNoTapMs = 30000.0;
	uint64_t clearTaps = 0;
	double lastClearJobMs = 0;
	roadsx::ClearanceStats lastClearance;
	bool clearanceOn() const { return m_choice.clearance != 0; }
	std::shared_ptr<const roadsx::Clearance> clearanceTable() const { return m_style.clearance; }

	// Ticket 4936: one post's ground hull (iso = world + (ox, oy)) and the plot of its anchor (the nearest plot centre; x
	// wrapped on a wrapped map, the hull moved with it). False for a post that is not well formed or off the map. Tests.
	// marginLeft (ticket 5850): the field's margin columns left of the map (FieldMarginLeft)
	static bool FootprintOfPost(const ClearancePost& p, uint32_t w, uint32_t h, bool wrap, float ox, float oy, uint32_t& plot,
	                            float anchor[2], std::vector<float>& hull, uint32_t marginLeft = 0);

private:
	void say(const char* fmt, ...) const;
	bool loudDue(int64_t n) const { return n <= 20 || n % 100 == 0; }
	bool readTable(const char* why);   // true when the bands changed
	void latchPillage(roadsx::MapIn& now);   // ticket 0892: FixPillageAtOnce 0's rule on a table read's bands
	void startWorker();
	void workerLoop();
	bool takeResult();
	void publishBridges(const roadsx::MapIn& m, const roadsx::Network& n);   // ticket 0808
	void withdrawBridges();

	struct Job
	{
		roadsx::MapIn in;
		roadsx::LayoutOptions style;
		uint32_t loadSeq = 0;
		float worldRect[4] = {0, 0, 0, 0};
		float ox = 0, oy = 0, margin = 0;
	};
	struct Result
	{
		roadsx::MapIn in;
		uint32_t loadSeq = 0;
		c5r::Status st;
		roadsx::Network net;
		roadsx::RoadDecals decals;
		std::shared_ptr<roadsx::RoadFootprint> footprint;
		c5r::Status footprintSt;
		double ms = 0, footprintMs = 0;
	};
	static void Produce(const Job& j, Result& r);
	// the EXE's route cells to clear (StockRouteClear) of a tap set, on the worker when threaded
	struct ClearJob
	{
		std::shared_ptr<const c5r::decal::DecalSet> tap;
		std::vector<SrvFeed::PlotRecord> plots;
		uint32_t w = 0, h = 0, loadSeq = 0;
		float band = 0, ox = 0, oy = 0;
		uint32_t marginLeft = 0;   // ticket 5850: the field's margin columns left of the map
	};
	struct ClearResult
	{
		std::shared_ptr<StockRouteClear> mask;
		c5r::Status st;
		double ms = 0;
		uint32_t tapGen = 0, loadSeq = 0;
	};
	static void BuildClear(const ClearJob& j, ClearResult& r);
	void takeClear(std::unique_ptr<ClearResult> r);
	// ticket 0979: the albedo's read and its silhouettes, on the worker when threaded
	struct RubbleResult
	{
		std::shared_ptr<roadsx::RubbleSilhouettes> sil;
		c5r::Status st;
		std::string origin;
		size_t bytes = 0;
		double ms = 0;
	};
	static void ReadRubble(const RoadsFileFn& read, RubbleResult& r);
	void takeRubble(std::unique_ptr<RubbleResult> r);
	// ticket 4936: the footprints of the slot's posts, kept per plot for the load (FootprintStore, the worker's alone: it is
	// touched only inside RunFootprints, which runs on the worker when threaded and in refresh() otherwise). A job is never
	// replaced, only appended to (its posts and drops would be lost otherwise).
	struct FootprintJob
	{
		std::vector<ClearancePost> posts;
		std::vector<uint32_t> drops;   // plots whose footprints go (their improvement or resource changed in the feed)
		uint32_t loadSeq = 0, w = 0, h = 0;
		bool wrap = false;
		uint32_t marginLeft = 0;   // ticket 5850: the field's margin columns left of the map
		float ox = 0, oy = 0;
	};
	struct FootprintResult
	{
		std::shared_ptr<const roadsx::Clearance> table;
		c5r::Status st;
		uint32_t loadSeq = 0;
		uint32_t kept = 0, bad = 0, overflow = 0, dropped = 0;
		size_t posts = 0;
		double ms = 0;
	};
	struct FootprintKey
	{
		uint32_t plot, file, part;
		int32_t ax, ay;   // the anchor in quarter iso samples (a skinned model: 0, 0; its footprints are joined)
		uint8_t kind;     // roads::HullKind (kHullCity for a city block or piece: never a reason to move)
		bool operator<(const FootprintKey& o) const
		{
			if(plot != o.plot) return plot < o.plot;
			if(file != o.file) return file < o.file;
			if(part != o.part) return part < o.part;
			if(ax != o.ax) return ax < o.ax;
			if(ay != o.ay) return ay < o.ay;
			return kind < o.kind;
		}
	};
	struct FootprintStore
	{
		uint32_t loadSeq = 0xFFFFFFFFu, w = 0, h = 0;
		struct Hull
		{
			std::vector<float> pts;   // iso x, y pairs
			uint32_t poses = 1;       // a skinned model's poses joined so far (at most kSkinnedPoses)
		};
		std::map<FootprintKey, Hull> hulls;
	};
	void runFootprints(FootprintJob& j, FootprintResult& r);   // on m_fpStore
	void queueFootprints();      // the slot's posts and the drops to the worker (or run here when unthreaded)
	void takeFootprints(std::unique_ptr<FootprintResult> r);
	uint64_t clearRouteHash() const;   // the footprints on route plots of m_in (a change asks for a production)
	// ticket 4934 W1 (extras.md X3.9a): the compose of a (tap set, road decals) pair, on the worker when threaded. The job
	// holds both by shared_ptr (immutable once published), so the render thread's later sets and productions never touch it.
	struct ComposeJob
	{
		std::shared_ptr<const c5r::decal::DecalSet> tap;
		std::shared_ptr<const roadsx::RoadDecals> roads;
		uint64_t version = 0;
		uint32_t loadSeq = 0;
		bool removeTapRoutes = true;
	};
	struct ComposeResult
	{
		std::shared_ptr<const c5r::decal::DecalSet> tap;
		uint64_t version = 0;
		uint32_t loadSeq = 0;
		std::shared_ptr<const c5r::decal::DecalSet> out;   // null when st failed
		c5r::Status st;
		roadsx::ComposeStats cs;
		double ms = 0;
	};
	static void Compose(const ComposeJob& j, ComposeResult& r);
	bool takeCompose();                  // a finished compose from the worker: in the cache, or dropped as stale
	void requestClear(const std::shared_ptr<const c5r::decal::DecalSet>& tap);   // the clear mask of a new tap set
	bool cacheFor(const std::shared_ptr<const c5r::decal::DecalSet>& tap) const;   // the cache holds (tap, version, load)
	void requestCompose(const std::shared_ptr<const c5r::decal::DecalSet>& tap);   // to the worker, unless queued already
	// the compose of tap with the roads in force on this thread (the unthreaded path: where "", the lines as before W1; the
	// hold's fallback: where names it, and a failure is cached for the pair)
	std::shared_ptr<const c5r::decal::DecalSet> composeHere(const std::shared_ptr<const c5r::decal::DecalSet>& tap, const char* where,
	                                                        bool cacheFailure);
	bool endHold();   // true when a hold was in progress (lastHoldPolls / lastHoldMs set)

	ExtrasLogFn m_log = nullptr;
	void* m_logCtx = nullptr;
	SceneRoadsOptions m_opt;
	RoadLayoutChoice m_choice;   // ticket 4940: RoadLayoutChoiceSlot() when made
	roadsx::LayoutOptions m_style;
	RoadsTableFn m_table;
	std::vector<SrvFeed::PlotRecord> m_rec;
	uint32_t m_w = 0, m_h = 0, m_tableGen = 0;
	bool m_haveTable = false, m_haveWorld = false, m_wrap = false, m_frozen = false, m_dirty = false;
	uint64_t m_lastDropped = 0;
	uint32_t m_loadSeq = 0;
	float m_worldRect[4] = {0, 0, 0, 0};
	float m_ox = 0, m_oy = 0;
	roadsx::MapIn m_in;
	// ticket 0892: per plot of this load (y * width + x), whether the first table read that held its route saw it pillaged
	// (1), intact (0) or not yet (-1); dropped with the route and at a new load. Kept for FixPillageAtOnce 0 only.
	std::vector<int8_t> m_madePillaged;

	// in force (ticket 4934 W1: shared with a queued or running ComposeJob; replaced, never changed in place)
	std::shared_ptr<const roadsx::RoadDecals> m_decals;
	bool m_haveDecals = false;
	uint64_t m_decalsVersion = 0;
	std::vector<c5r::decal::DecalRect> m_pendingRects;
	bool m_pending = false, m_firstSwitch = false;
	uint32_t m_gen = 0;
	std::shared_ptr<const c5r::decal::DecalSet> m_lastTap;   // the newest tap set composed (the first change's route curves)
	std::shared_ptr<const roadsx::RoadFootprint> m_footprint;
	std::shared_ptr<StockRouteClear> m_clear;
	uint64_t m_cutVersion = 0;
	std::shared_ptr<const RoadBridgePlacer> m_bridges;   // ticket 0808: in BridgePlacerSlot while not null
	// compose cache: the tap set and the decals version it was made from
	std::shared_ptr<const c5r::decal::DecalSet> m_cacheTap, m_cacheOut;
	uint64_t m_cacheVersion = 0;
	// ticket 4934 W1: the pair last queued on the worker (null tap: none outstanding), the hold in progress (m_holdFrom < 0:
	// none) and the refresh() count it started at
	std::shared_ptr<const c5r::decal::DecalSet> m_reqTap;
	uint64_t m_reqVersion = 0;
	uint32_t m_reqLoad = 0;
	double m_holdFrom = -1;
	int64_t m_refreshes = 0, m_holdRefresh0 = 0;
	uint32_t m_clearTapGen = 0xFFFFFFFFu, m_clearLoad = 0xFFFFFFFFu;
	const c5r::decal::DecalSet* m_clearTap = nullptr;
	std::string m_lastErr;

	// the worker: one job slot (a newer input replaces a queued one), one result slot
	std::thread m_worker;
	mutable std::mutex m_mx;
	std::condition_variable m_cv;
	bool m_stop = false, m_running = false, m_working = false;
	std::unique_ptr<Job> m_job;
	std::unique_ptr<Result> m_result;
	std::unique_ptr<ClearJob> m_clearJob;
	std::unique_ptr<ClearResult> m_clearResult;
	std::unique_ptr<ComposeJob> m_composeJob;         // ticket 4934 W1: first after the rubble read (a newer pair replaces it)
	std::unique_ptr<ComposeResult> m_composeResult;
	// ticket 4934 W1: the sets a taken compose replaced (the previous composed set, about 1 ms to free on the huge save when
	// this is its last owner), released on the worker after the compose
	std::vector<std::shared_ptr<const c5r::decal::DecalSet>> m_retire;
	// ticket 0979: the albedo read handed to the worker, its result, and whether productions wait for it
	RoadsFileFn m_rubbleRead;
	std::unique_ptr<RubbleResult> m_rubbleResult;
	bool m_rubblePending = false;
	// ticket 4936: the footprint job waiting (appended to), its result, the worker's store; on this thread the drops not yet
	// handed on, the feed's improvement / resource per plot at the last table read, the route hash of the table in force and
	// whether the "no model tap" line was written
	std::unique_ptr<FootprintJob> m_fpJob;
	std::unique_ptr<FootprintResult> m_fpResult;
	FootprintStore m_fpStore;
	std::vector<uint32_t> m_fpDrops;
	std::vector<uint64_t> m_fpFeed;
	uint64_t m_fpRouteHash = 0;
	double m_fpLineMs = -1e30;     // ticket 4936: the last footprints line (at most one per kClearLineMs; the rest counted)
	int64_t m_fpLinesHeld = 0;
	bool m_fpNoTapSaid = false, m_fpArmed = false;
	uint64_t m_fpTaps0 = 0;   // the slot's tap count when this producer armed it
	uint32_t m_fpLastLogged[4] = {0, 0, 0, 0};   // the rule's figures last written (all 0: nothing written until it acts)
	double m_fpNoTapFrom = -1;                   // when the roads were first in force without a tap frame seen
};

}  // namespace srvextras
