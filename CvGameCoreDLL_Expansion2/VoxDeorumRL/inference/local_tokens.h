// Installed from simulator/include/replica/local_tokens.h. Edit that source, then reinstall.

#ifndef VOX_SIMULATOR_LOCAL_TOKENS_H
#define VOX_SIMULATOR_LOCAL_TOKENS_H

// The local token adapter of docs/data/inputs/local-tokens.md: it turns one tactical decision of the
// staged context and any native search node into the packed model rows of the token format. Capture
// and the learned provider share this one code path. A reward view root, one with an open scoring label,
// also holds the reward model's view: tokens on the crop the actor does not observe follow its own, and
// truth rows give the true values of the actor's tokens where its knowledge differs.

#include "actor_host.h"
#include "damage_rolls.h"
#include "token_rows.h"

#include <array>
#include <cstdint>
#include <map>
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include <optional>
#endif
#include <set>
#include <string>
#include <vector>

struct GradeReference;

namespace localTokens {

// Format the walk status and command index for diagnostics.
std::string WalkFailureText(DecisionStatus status, const DecisionFailure& failure);

// Covers the token selection rule and constants, coordinates, enums, legality mapping, and schemas. Version 32
// adds pillage, sight, withdrawal and capture facts, splits tile defense by side, packs narrower columns and forecasts
// retreats and signed damage taken. Version 33 prices every unit as the grade does, adds the unit base, and shows
// maximum movement for every unit and the strength, range and attacks of remembered ones. Version 34 shows every
// unit's anti-air ability and what our anti-air does to the enemy aircraft of each exposure row. Version 35 offers
// unopposed air sweeps and stores no origin in aircraft attack options. Version 36 links each attack option to its
// defender and interceptor, lists the victims of unopposed sweeps, and drops the per-tile interceptor rows.
// Version 37 offers fighter patrols and shows their duty, and plans no patrol of its own.
const u32 kAdapterVersion = 37;
// Covers the reward view rules: its own tokens and the truth rows. A rollout template's collector.viewContract
// must name it.
const u32 kRewardViewVersion = 3;
// The plots around a zone parent's own that its area adds, in both the region bit and the tactical grade.
const int kZoneAreaMargin = 2;
// Target ring radius R_tgt, target relevance distance D_tgt, crop margin M, and fog-hazard radius.
const int kTargetRingRadius = 2;
const int kTargetCoreDistance = 6;
const int kMarginRadius = 2;
const int kFogHazardRadius = 3;
// Native ring iteration covers radii up to five, which bounds the attack-range term of the core.
const int kMaxRingRadius = 5;
// Fixed size of the combat class code range (1 for none, 2 + class ID). The contract publishes it before any rules
// load, so the model's adjacency channels keep one width across datasets. Begin throws when the rules need more.
const int kCombatClassCodes = 32;
// Tiles farther than this from the anchor store no coordinates: the search area, the largest attack
// ring, and the margin, the farthest a crop tile of a unit inside the search area can lie.
const int kPositionRadius = kSearchAreaDistance + kMaxRingRadius + kMarginRadius;

// One published column: its snake_case name, type code, and byte width.
struct ColumnSchema
{
    const char* name;
    const char* type;
    u32 size;
};

// One published table: its name, packed column order, and row size.
struct TableSchema
{
    const char* name;
    std::vector<ColumnSchema> columns;
    u32 rowSize;
};

// Returns the table schemas in CONTRACT order.
const std::vector<TableSchema>& TableSchemas();

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// A root's reward view and frozen grade settings.
struct RequestMarkers
{
    const GradeReference* reference = 0;
    std::optional<u8> goldOverride;
    bool rewardView = false;
    // The admitted label's roster, gold divisor, army value, GradeGroundBase, and each area plot's ground stake by
    // plot index, shared by all roots of its engagement. labelGoldScale marks a labeled request.
    std::set<UnitRef> rosterLineages;
    std::set<UnitRef> civilianLineages;
    std::optional<double> labelGoldScale;
    double labelUnitBase = 0.0;
    double labelGroundBase = 0.0;
    std::map<i32, double> labelGroundStakes;
};

// One living roster unit, with its current identity and persistent lineage.
struct RosterUnit
{
    UnitRef ref;
    UnitRef lineage;
    bool participant = false;
};

// Returns every living military unit of the player on the area, plus admitted participants.
std::vector<RosterUnit> BuildRoster(const PolicyContext& staged, i8 player,
    const std::vector<UnitRef>& participants, const std::set<i32>& area);
#endif

// Adds the plots one participant's area covers: for a land or sea unit, every plot within its attack range of
// a plot SearchAreaReach finds; for an aircraft with the air search, the plots it can strike or sweep from each
// plot its carrier can launch it from. With airTargets, an aircraft's plots also join that set. The plots it
// acts from where it stands also count: an aircraft's own plot, and for a unit outside the search area, which
// native search can still attack from, the plots within its attack range of it. They go into start when given,
// else into area. Target distances must be prepared and native globals bound to staged.
void AddUnitArea(const PolicyContext& staged, const CvTacticalPosition& root, const CvUnit* unit,
    std::set<i32>* area, std::set<i32>* airTargets = 0, std::set<i32>* start = 0);

// Adds a zone's plots and every plot within kZoneAreaMargin of them.
void AddZoneArea(const PolicyContext& context, const std::set<i32>& zonePlots, std::set<i32>* area);

// Answers whether a zone has no city in the context's zone records, which makes a request in it a field request.
bool FieldZone(const PolicyContext& context, i32 zoneId);

// Answers whether a unit standing on a plot takes a trade route of a team whose unit steps onto it, as native
// CvGameTrade::StepUnit's auto-plunder decides: the unit must be a combat unit that can defend, the route team
// must see it on that plot and be at war with it, it must not be embarked there, and with MOD_GLOBAL_NO_OCEAN_PLUNDERING the
// plot must not be deep water. It runs the DLL's CanPlunderTradeStep. Native globals must be bound.
bool PlundersTradeStep(const CvUnit& unit, const CvPlot& plot, TeamTypes routeTeam);

struct AdapterRequest;

// The plot sets of one request. core holds the participants' areas (AddUnitArea) and farOwn the plots they act
// from where they stand; targetArea the plots within kTargetRingRadius of a known target within
// kTargetCoreDistance of a core plot; and area the request area, which the region bit and the tactical grade
// read: for a zone with a city the core plus the zone's plots widened by kZoneAreaMargin, for a field or
// operation request each land or sea participant's plot widened by kZoneAreaMargin plus the target area, and
// nothing for a request without a parent.
struct RequestPlots
{
    std::set<i32> core;
    std::set<i32> farOwn;
    std::set<i32> airTargets;
    std::set<i32> targetArea;
    std::set<i32> area;
};

// Builds a request's plot sets from its participants and the request's parent and target. Target distances
// must be prepared and native globals bound to staged.
RequestPlots BuildRequestPlots(const PolicyContext& staged, const CvTacticalPosition& root,
    const std::vector<const CvUnit*>& participants, const AdapterRequest& request);

// Everything the adapter needs beyond the staged context.
struct AdapterRequest
{
    // Creates an empty request with neutral flavors and every command family allowed.
    AdapterRequest();
    // The requested participants in native order.
    std::vector<UnitRef> participants;
    // The engagement target plot, or -1.
    i32 targetPlotIndex;
    // True when the native caller supplied the target, so it may be shown unrevealed.
    bool targetNativeSelected;
    // The decision march mode: 0 none, 1 Gather or Reinforce, 2 Withdraw. A marching request's target is
    // the operation's waypoint or the withdrawal destination for this turn.
    u8 march;
    // True when every participant must end on its start plot.
    bool returnToStart;
    // Allowed command kinds as PolicyActionFamily bits.
    u32 actionFamilies;
    // The request flavors as the search reads them, 0 to 100.
    u8 flavors[kMilitaryFlavorCount];
    // The engagement parent's token kind and its zone or operation id.
    TokenParentKind kind;
    i32 parentId;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // The scoring log's valuation and reward view markers, or null without a scoring log. Its markers
    // say so.
    const RequestMarkers* markers = nullptr;
#endif
};

// Builds the adapter request from the staged context's applied request.
AdapterRequest RequestFromContext(const PolicyContext& context, u32 actionFamilies = POLICY_ACTION_ALL);

// One danger source token: a unit or city native danger counts against a crop tile.
struct DangerSourceToken
{
    // ENTITY_UNIT or ENTITY_CITY.
    u8 kind;
    // The unit or city token.
    i16 token;
    // True when the source comes from native attacker memory rather than current sight.
    bool remembered;
};

// Host-only token mapping, never stored: token indexes back to native identities.
struct TokenMap
{
    // Tile token to plot index: crop tiles, then context tiles.
    std::vector<i32> tilePlots;
    // Number of crop tiles at the front of tilePlots.
    i32 cropTileCount;
    // Number of tiles without stored coordinates, past the layout limit of a wrapped map.
    i32 unplacedTiles;
    // Unit token to owner-qualified unit.
    std::vector<UnitRef> units;
    // City token to owner-qualified city.
    std::vector<CityRef> cities;
    // Side token to player; side 0 is the acting player.
    std::vector<i8> sidePlayers;
    // Participant unit tokens in native participant order.
    std::vector<i16> participants;
    // The anchor plot of the local coordinates.
    i32 anchorPlot;
    // Danger sources of crop tiles, in token order.
    std::vector<DangerSourceToken> dangerSources;
    // Returns the tile token of a plot, or -1.
    i16 TileOf(i32 plotIndex) const;
    // Returns the unit token of a unit, or -1.
    i16 UnitOf(const UnitRef& unit) const;
    // Returns the city token of a city, or -1.
    i16 CityOf(const CityRef& city) const;

    std::map<i32, i16> tileByPlot;
    std::map<UnitRef, i16> unitByRef;
    std::map<CityRef, i16> cityByRef;
};

// The adapter's encoding of one decision root: the rows a provider reads and the host-only map
// that turns its token operands back into native units and plots.
struct RootEncoding
{
    // Creates an empty encoding.
    RootEncoding();
    DecisionRow decision;
    std::vector<SideRow> sides;
    // State 0 of the decision.
    TokenState state;
    TokenMap map;
};

// Formats one list column of the live prediction log: the values separated by semicolons, or "empty" for a
// recorded list with no entries. A blank column means the list was not recorded.
std::string RecordedList(const std::vector<i32>& values);

// Returns the area column of an encoded root: the sorted plots of its region tiles, which are the request
// area, or "" for a request without a parent, which has no tactical grade.
std::string RequestAreaField(const RootEncoding& root);

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Reduces one state of a reward view root to the actor's view: the token prefixes the decision row
// names, the edges among them, carriers outside them cleared, and no truth rows. The reward view adds no tiles,
// so every tile stays. A root without a reward view keeps every row.
void ActorView(const DecisionRow& decision, TokenState* state);

// Overwrites the base tile, unit, and city columns with their truth values where present.
void ApplyTruth(TokenState* state);

// Reduces a reward view root's token map to the actor's view: only the tokens inside the prefixes the
// decision row names, and danger sources among them. A root without a region keeps every entry.
void ActorMap(const DecisionRow& decision, TokenMap* map);

// One enemy route claim at the last node the adapter encoded, in native terms, which only the trade claim trace
// (VOX_SIMULATOR_TRADE_TRACE) reads: the route's connection id, the claiming step from 0 and its plot, the claimant,
// and the intercept gold the claim adds to an actor token (0 for any other claimant).
struct TradeClaimTrace
{
    i32 route;
    u32 step;
    i32 plot;
    UnitRef claimant;
    f32 gold;
};

// Where the last node the adapter encoded puts one of the acting player's actor unit tokens, and whether the unit is
// alive there, for the trade claim trace.
struct ActorPlotTrace
{
    UnitRef unit;
    i32 plot;
    bool alive;
};
#endif

// Named sections of one node encoding, in execution order.
enum EncodeSection
{
    ENCODE_LEGAL_COMMANDS, ENCODE_ADJACENCY, ENCODE_SETUP, ENCODE_TRADE, ENCODE_TILES, ENCODE_UNITS,
    ENCODE_CITIES, ENCODE_TRUTH, ENCODE_REACH, ENCODE_ATTACK, ENCODE_EXPOSURE,
    ENCODE_LEGAL_ROWS, ENCODE_SECTION_COUNT
};
using EncodeSections = std::array<std::uint64_t, ENCODE_SECTION_COUNT>;

class LocalTokenAdapter;

// One beam parent's legal trials. Store only changed actor rows while the scorer chooses
// plausible commands. Native child pointers expire as soon as the trial ends.
class CommandTrials
{
public:
    // Enumerate the mask and save the child projections under the same keys as the model rows.
    DecisionStatus Collect(SimulatorNodeWalk& walk, const LocalTokenAdapter& adapter,
        std::vector<PolicyCommand>* legal, bool* end, DecisionFailure* failure);
    // Recover the resolved command (including swap destinations) and its projected actor state.
    bool Read(const LegalRow& row, PolicyCommand* command, TokenState* projection, std::string* reason) const;

private:
    struct Change
    {
        PolicyCommand command;
        std::vector<std::pair<size_t, UnitRow>> units;
        std::vector<std::pair<size_t, CityRow>> cities;
        std::string error;
    };
    TokenState parent_;
    std::map<std::array<int, 4>, Change> changes_;
};

// Builds the knowledge boundary view and token set of one decision once, then encodes the root and
// any native node of that decision. Values that depend only on the staged context and a few node
// facts are remembered for the decision, so the walk's later encodings reuse them. The staged context must outlive the adapter's use, and native
// globals must stay bound to it: a caller of a session that owns its native state holds a
// ScopedNodeRead around each call.
class LocalTokenAdapter
{
public:
    // Creates an adapter with no decision.
    LocalTokenAdapter();
    // Start at a successfully begun walk and replace the requested roster with admitted participants.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    bool BeginWalk(const PolicyContext& staged, const SimulatorNodeWalk& walk, AdapterRequest& request,
        std::string* reason);
#else
    bool BeginWalk(const SimulatorNodeWalk& walk, std::string* reason = nullptr);
#endif
    // Encode the current node with this walk's legal commands and end permission.
    bool EncodeCurrent(SimulatorNodeWalk& walk, TokenState* state, std::string* reason,
        EncodeSections* sections = nullptr, std::uint64_t* legalTotal = nullptr,
        std::uint64_t* adapterTotal = nullptr, CommandTrials* trials = nullptr) const;
    // Selects the tokens of one decision from the staged context and its native root position. On a reward
    // view root, the reward view's tokens follow the actor's.
    bool Begin(const PolicyContext& staged, const CvTacticalPosition& root, const AdapterRequest& request,
        std::string* reason = 0);
    // Encodes one node with the caller's legal commands. Reach rows come from the node's native
    // reach cache, which this fills if the node has pending updates.
    bool Encode(const CvTacticalPosition& node, const std::vector<PolicyCommand>& legal, bool endOfPlanLegal,
        TokenState* out, std::string* reason = 0, EncodeSections* sections = nullptr) const;
    // Read actor unit outcomes and cities for beam comparison, omitting the rest of the model input.
    bool ProjectActors(const CvTacticalPosition& node, TokenState* projection, std::string* reason) const;
    // Returns the host-only token mapping.
    const TokenMap& Map() const { return map_; }
    // Returns the decision row, with the actor token prefixes of a reward view root.
    const DecisionRow& Decision() const { return decision_; }
    // Returns the side rows, which no state changes.
    const std::vector<SideRow>& Sides() const { return sides_; }
    // Returns the local coordinates of one tile token and whether it is a core tile, which no state changes,
    // and answers whether the tile is placed; an unplaced tile has coordinates 0.
    bool TileGeometry(size_t token, i16* q, i16* r, bool* core) const
    {
        const TileFacts& facts = tiles_[token];
        *q = facts.q;
        *r = facts.r;
        *core = facts.core;
        return facts.placed;
    }
    // Maps one command to its label row.
    bool CommandToRow(const PolicyCommand& command, u16 step, CommandRow* row) const;
    // Maps one legal command to its mask row.
    bool CommandToLegal(const PolicyCommand& command, LegalRow* row) const;
    // Maps one mask row back to the command it names at a node.
    bool RowToCommand(const CvTacticalPosition& node, const LegalRow& row, PolicyCommand* command) const;
    // Returns the root typical unit worth, the divisor of every unit value and the unit base, or 0 when unknown.
    double TypicalWorth() const { return typicalWorth_; }
    // Returns the root gold scale G, the divisor of every gold column, or 0 when unknown.
    double GoldScale() const { return goldScale_; }
    // Returns the staged context the decision was selected from.
    const PolicyContext* Context() const { return context_; }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Returns the enemy route claims at the last encoded node, for the trade claim trace. Empty while the trace is off.
    const std::vector<TradeClaimTrace>& TradeClaims() const { return tradeClaims_; }
    // Returns the actor unit token plots at the last encoded node, empty when it showed no route or the trade claim
    // trace is off, for that trace.
    const std::vector<ActorPlotTrace>& ActorPlots() const { return actorPlots_; }
#endif

private:
    // Root facts of one tile token.
    struct TileFacts
    {
        i32 plot;
        i16 q;
        i16 r;
        bool crop;
        bool core;
        // False when the tile breaks the layout limit; q and r are then 0.
        bool placed;
        bool revealed;
        bool visible;
        bool rootTactical;
        // Inside the request's area.
        bool region;
    };
    // Root facts of one unit token.
    struct UnitFacts
    {
        UnitRef ref;
        i32 rootPlot;
        i8 side;
        bool owned;
        bool visible;
        bool remembered;
        bool participant;
        bool rootStats;
        i16 startTile;
        int rootHp;
        // Immutable roster membership and native army membership at this root.
        bool roster;
        bool protectedCivilian;
        bool army;
        // The caravan of a route with trade_steps rows.
        bool trade;
        // Full price over the typical unit worth, with the acting player's founding cost in both views.
        bool valueKnown;
        f32 value;
    };
    // Root facts of one trade route the tokens show: its caravan token, owner, domain, the plots of the cities whose
    // capture cancels it, and the plot of every step its next trade movement takes, with the tile token of the steps
    // that have rows (-1 for the others), and its native connection id.
    struct RouteFacts
    {
        i16 trader;
        i32 connection;
        bool own;
        TeamTypes team;
        DomainTypes domain;
        std::vector<i32> cutPlots;
        std::vector<i32> plots;
        std::vector<i16> tiles;

        // Answers whether a node that captures these city plots cancels the route, as native ClearAllCityTradeRoutes
        // does when it takes the origin, the destination, or a city on a sea route's path.
        bool Cut(const std::set<i32>& capturedCities) const
        {
            for (const i32 plot : cutPlots)
                if (capturedCities.count(plot) != 0) return true;
            return false;
        }
    };
    // Root facts of one city token.
    struct CityFacts
    {
        CityRef ref;
        i32 plot;
        i8 side;
        bool owned;
        bool visible;
        bool remembered;
        bool statsKnown;
        bool valueKnown;
        f32 value;
        // The value the reward view shows.
        bool truthValueKnown;
        f32 truthValue;
        // The gold the acting player expects from capturing the city, before the gold scale; 0 when it cannot.
        double captureGold;
    };
    // One unit token's half-open range in the sorted reach rows of one encoded state.
    struct ReachSpan
    {
        size_t first;
        size_t last;
    };

    // What the plan has done to one unit at a node: its plot, the damage it has taken, all its hit points once it is
    // killed, and whether it has used its withdrawal.
    struct UnitCondition
    {
        i32 plot;
        int damage;
        bool killed;
        bool escaped;
    };

    // Starts reading a node: its captured cities, the interceptions the plan used up, and no unit conditions yet.
    void StartNode(const CvTacticalPosition& node) const;
    // Returns one unit's condition at the node StartNode last read. Every row that asks whether a unit is alive, how
    // hurt it is or where it stands reads this.
    const UnitCondition& ConditionAt(const CvTacticalPosition& node, const CvUnit& unit) const;
    // Builds one tile row at a node, as the actor knows it or, with truth, as the reward view shows it.
    TileRow EncodeTile(size_t token, const CvTacticalPosition& node, bool truth) const;
    // Reads a tile's ground weight from what the root shows, or with truth from the whole root, and its ground stake:
    // the label's frozen stake for a labeled request, otherwise from the root's owner.
    void RootGround(const TileFacts& facts, bool truth, double* weight, double* stake) const;
    // Builds one unit row at a node, as the actor knows it or, with truth, as the reward view shows it.
    bool EncodeUnit(size_t token, const CvTacticalPosition& node, bool truth, UnitRow* row, std::string* reason,
        bool project = false) const;
    // Builds one city row at a node, as the actor knows it or, with truth, as the reward view shows it.
    CityRow EncodeCity(size_t token, const CvTacticalPosition& node, bool truth) const;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Appends the truth rows of the actor's tokens whose reward view row differs from the base row.
    bool EncodeTruth(const CvTacticalPosition& node, TokenState* state, std::string* reason) const;
#endif
    // Returns the tile token of a plot among the actor's tiles, or -1.
    i16 ActorTileOf(i32 plotIndex) const;
    // Appends one participant's reach rows at a node.
    bool EncodeReach(size_t participant, const CvTacticalPosition& node, std::vector<ReachRow>* rows,
        std::string* reason) const;
    // Builds one contiguous [first, last) reach range per unit token from rows sorted by (unit, tile).
    static std::vector<ReachSpan> BuildReachSpans(const std::vector<ReachRow>& reach, size_t unitCount);
    // Answers whether one unit token's sorted reach range holds one tile.
    static bool InReach(const std::vector<ReachRow>& reach, const ReachSpan& span, i16 tile);
    // Returns the side token of a player, or -1.
    i8 SideOf(i8 player) const;
    // Appends the attack option rows of every available participant at a node, from the reach rows
    // already in the state and their unit token ranges (local_combat.cpp).
    // With only set, appends that unit token's rows alone.
    void EncodeAttackOptions(const CvTacticalPosition& node, const std::vector<ReachSpan>& reachSpans, TokenState* state,
        i16 only = -1) const;
    // Appends an aircraft group leader's air strike and air sweep rows with the air search on.
    void EncodeAirOptions(const CvTacticalPosition& node, i16 token, const SUnitStats& stats, const CvUnit& unit,
        TokenState* state) const;
    // Returns the expected tactical gold of one attack on a plot, as a share of the gold scale (local_combat.cpp).
    f32 AttackGold(const CvTacticalPosition& position, const CvUnit& attacker, const CvPlot& origin, const CvPlot& target,
        const CvUnit* defender, int dealt, double kill, double advance) const;
    // Fills interceptions_: what the plan's air strikes and sweeps did to each enemy interceptor they met, and its sweeps
    // without an interceptor to each unit they hit.
    void FillInterceptions(const CvTacticalPosition& node) const;
    // Fills the anti-air columns of one unit row that already holds its hit points and flags, and returns the
    // on-duty flag or 0. Spent interceptions and duty stay blank unless the row may show them.
    u32 EncodeAntiAir(const CvTacticalPosition& node, const UnitFacts& facts, bool visible, UnitRow* row) const;
    // Returns the plot and range of every visible jammer of one enemy team that is alive at a node (local_combat.cpp).
    std::vector<std::pair<const CvPlot*, int> > KnownJammers(const CvTacticalPosition& node, TeamTypes enemy) const;
    // Fills what our side does to the aircraft of every air exposure row (local_combat.cpp).
    void FillAirExposure(const CvTacticalPosition& node, TokenState* state) const;
    // Returns the token of a unit an attack option links, or -1 when the unit is null or has none. The native selection
    // that names the unit already restricts it to what the acting team knows.
    i16 LinkedUnit(const CvUnit* unit) const;
    // Links a strike's row to the victim it resolves against, which is the target's city when defender is null, and to
    // the interceptor expected to meet it.
    void LinkStrike(const CvUnit* defender, const CvPlot& target, const CvUnit* interceptor, AttackOptionRow* row) const;
    // Returns the gold of the row the model saw at parent for one pillage or attack assignment of the child that
    // follows it: the actor's pillage_gold at the pillaged tile, or the attack_options gold keyed by actor,
    // origin (-1 for an aircraft), target, and sweep. Zero for any other assignment or when no row matches.
    f32 StepGold(const CvTacticalPosition& parent, const STacticalAssignment& assignment) const;
    // Fills planGold_ with each unit token's gold from its own pillage and attack commands between the root and
    // the node, each read from the state before it (StepGold).
    void FillPlanGold(const CvTacticalPosition& node) const;
    // Appends the trade_steps rows of every shown route at a node and fills interceptGold_.
    void EncodeTradeSteps(const CvTacticalPosition& node, TokenState* state) const;
    // Appends the exposure rows of every owned unit and city at a node, from the reach rows, their
    // unit token ranges, and attack option rows already in the state, and the plunder rows of our caravans at
    // their next trade steps (local_combat.cpp).
    bool EncodeExposure(const CvTacticalPosition& node, const std::vector<ReachSpan>& reachSpans, TokenState* state,
        std::string* reason) const;

    // A reach row's key: unit token, plot, moves left, maximum moves, and a planned pillage there.
    typedef std::array<int, 5> ReachKey;
    // An exposure call's key: entity kind and token, plot, the killed target's plot and its enemy
    // unit's owner and id (-1 for none), and the entity's own damage.
    typedef std::array<int, 7> ExposureKey;

    const PolicyContext* context_;
    i8 player_;
    i8 team_;
    TokenMap map_;
    DecisionRow decision_;
    std::vector<SideRow> sides_;
    // Known root units' fixed combat-class adjacency rates, in (unit, combat_class) order.
    std::vector<AdjacencyModifierRow> adjacencyModifiers_;
    std::vector<TileFacts> tiles_;
    std::vector<UnitFacts> units_;
    std::vector<CityFacts> cities_;
    double typicalWorth_;
    double goldScale_;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // A labeled request's frozen ground stakes by plot (RequestMarkers::labelGroundStakes), which RootGround reads in
    // place of the root's owners. Empty with labeledGround_ false for an unlabeled request.
    bool labeledGround_ = false;
    std::map<i32, double> labelGroundStakes_;
#endif
    // The grade's friends of the acting player, which the friend relation code marks.
    std::set<i8> friends_;
    // Players whose staged diplomacy or ties to a presumed team signal a possible war.
    std::set<i8> presumed_;
    // The root node Begin read, where plan gold starts.
    const CvTacticalPosition* root_;
    // The plan gold of each unit token at the node being encoded (FillPlanGold).
    mutable std::map<i16, f32> planGold_;
    // What the plan did to one enemy interceptor or sweep victim: the interceptions it used up and its damage from sweeps.
    struct InterceptionTally
    {
        int used;
        int damage;
    };
    // What StartNode reads of the node being encoded, and the conditions ConditionAt has worked out there.
    mutable std::map<UnitRef, InterceptionTally> interceptions_;
    mutable std::set<i32> capturedCities_;
    mutable std::map<UnitRef, UnitCondition> conditions_;
    // The routes with trade_steps rows, in caravan token order.
    std::vector<RouteFacts> routes_;
    // Units on a route's step plot that have no actor token, so no plan moves them: our own units off the crop and
    // foreign units the acting team sees there.
    std::map<i32, std::vector<const CvUnit*> > stepOccupants_;
    // The intercept gold of each unit token at the node being encoded (EncodeTradeSteps).
    mutable std::map<i16, f32> interceptGold_;
    // The enemy route claims and actor token plots EncodeTradeSteps last saw, which the trade claim trace reads.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    mutable std::vector<TradeClaimTrace> tradeClaims_;
    mutable std::vector<ActorPlotTrace> actorPlots_;
#endif
    // StepGold by the child's assignment history up to the step's assignment, which with the root fixes the step.
    mutable std::map<std::vector<i32>, f32> stepGold_;
    // Memos for the decision Begin selected; Begin clears them.
    mutable DamageClassMemo damageClasses_;
    mutable std::map<ReachKey, ReachRow> reachRows_;
    // Exposure rows hold for the node damage, destroyed foreign units and captured cities they were computed under,
    // which the last encoding recorded here.
    mutable std::map<ExposureKey, std::vector<ExposureRow> > exposureRows_;
    mutable std::vector<std::pair<int, int> > exposureDamage_;
    mutable std::set<UnitRef> exposureDestroyed_;
    mutable std::set<i32> exposureCaptured_;
    mutable PlannedEnemyContainer exposurePlanned_;
    // Where retreated defenders can reach, for exposure rows after a predicted retreat.
    mutable CDangerCache coverage_;
};

} // namespace localTokens

// Vox Deorum: reads the protected node state the local token adapter needs. CvTacticalPosition
// declares this class a friend through the extraction manifest, like the command adapter.
class VoxLocalTokenAccess
{
public:
    // Returns the node's cached native reach for one unit state.
    static const ReachablePlots& Reach(const CvTacticalPosition& node, const SUnitStats& unit)
    {
        return node.getReachablePlotsForUnit(unit);
    }
};

#endif
