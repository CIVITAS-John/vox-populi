// Installed from simulator/src/replica/tactical/local_tokens.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#include "../commands/simulator_native_helpers.h"

#include "execution/grade.h"
#include "execution/names.h"
#include "replica/local_values.h"
#include "local_actor.h"
#include "timing.h"
#else
#include "local_tokens.h"
#include "simulator_native_helpers.h"
#include "CvUnitCombat.h"
#include "local_values.h"
#include "local_actor.h"
#endif

#include <algorithm>
#include <climits>
#include <cstring>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string>

// Native ring sizes defined by the extracted source's prologue.
extern int RING_PLOTS[6];

namespace localTokens {

// Formats one decision failure for a diagnostic.
std::string WalkFailureText(DecisionStatus status, const DecisionFailure& failure)
{
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    return std::string(DecisionStatusName(status)) + " at command " + std::to_string(failure.commandIndex) + ": " +
        (failure.reason != 0 ? failure.reason : "");
#else
    return std::to_string(status) + " at command " + std::to_string(failure.commandIndex) + ": " +
        (failure.reason ? failure.reason : "");
#endif
}

// Bind only the units the walk admits, in its native order.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
bool LocalTokenAdapter::BeginWalk(const PolicyContext& staged, const SimulatorNodeWalk& walk,
    AdapterRequest& request, std::string* reason)
{
#else
bool LocalTokenAdapter::BeginWalk(const SimulatorNodeWalk& walk, std::string* reason)
{
    if (!walk.Valid())
    {
        if (reason != 0) *reason = "local-tokens-invalid-walk";
        return false;
    }
    const LiveEngagement& staged = walk.Engagement();
    STacticalStopScope stops(staged.movement);
    AdapterRequest request = RequestFromContext(staged, staged.families);
#endif
    request.participants.clear();
    for (const SimulatorWalkParticipant& participant : walk.Participants())
        request.participants.push_back(participant.unit);
    return Begin(staged, walk.Node(), request, reason);
}

// Match the sorted mask by operands, independent of enumeration order and actor-view filtering.
static std::array<int, 4> TrialKey(const LegalRow& row)
{
    return {{row.kind, row.actor, row.tile, row.partner}};
}

// Packed token rows have no padding. Keep changes to any actor, including cargo and splash damage.
template<class Row>
static void ChangedRows(const std::vector<Row>& parent, const std::vector<Row>& child,
    std::vector<std::pair<size_t, Row>>& changes)
{
    for (size_t i = 0; i < parent.size(); ++i)
        if (std::memcmp(&parent[i], &child[i], sizeof(Row)) != 0) changes.emplace_back(i, child[i]);
}

// The walk binds the native context for the callback. Reuse one scratch projection across siblings.
DecisionStatus CommandTrials::Collect(SimulatorNodeWalk& walk, const LocalTokenAdapter& adapter,
    std::vector<PolicyCommand>* legal, bool* end, DecisionFailure* failure)
{
    changes_.clear();
    TokenState scratch;
    std::string error;
    // Capture the parent only once, inside the valid walk's binding.
    const LegalTrial observe = [&](const PolicyCommand& command, const CvTacticalPosition& child)
    {
        LegalRow row;
        if (!adapter.CommandToLegal(command, &row)) return; // Encode reports an unmappable row.
        if (changes_.empty()) adapter.ProjectActors(walk.Node(), &parent_, &error);
        auto inserted = changes_.emplace(TrialKey(row), Change{});
        auto& change = inserted.first->second;
        if (!inserted.second)
        {
            if (!(change.command == command)) change.error = "ambiguous legal command";
            return;
        }
        change.command = command;
        change.error = error;
        if (!error.empty() || !adapter.ProjectActors(child, &scratch, &change.error)) return;
        ChangedRows(parent_.units, scratch.units, change.units);
        ChangedRows(parent_.cities, scratch.cities, change.cities);
    };
    return walk.LegalCommands(legal, end, failure, &observe);
}

// Reconstruct only a scored candidate. The child's legal mask belongs to its later expansion.
bool CommandTrials::Read(const LegalRow& row, PolicyCommand* command, TokenState* projection, std::string* reason) const
{
    const auto found = changes_.find(TrialKey(row));
    if (found == changes_.end() || !found->second.error.empty())
    {
        *reason = found == changes_.end() ? "missing legal trial" : found->second.error;
        return false;
    }
    const auto& change = found->second;
    *command = change.command;
    *projection = parent_;
    for (const auto& unit : change.units) projection->units[unit.first] = unit.second;
    for (const auto& city : change.cities) projection->cities[city.first] = city.second;
    return true;
}

// Ask the walk for legality before borrowing the node so a stale walk fails without reading it.
bool LocalTokenAdapter::EncodeCurrent(SimulatorNodeWalk& walk, TokenState* state, std::string* reason,
    EncodeSections* sections, std::uint64_t* legalTotal, std::uint64_t* adapterTotal, CommandTrials* trials) const
{
    std::vector<PolicyCommand> legal;
    bool endOfPlan = false;
    DecisionFailure failure;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    std::uint64_t legalOnly = 0;
    simulatorTiming::ElapsedSpan legalSpan(legalTotal ? legalTotal : sections != nullptr ? &legalOnly : nullptr);
#endif
    const DecisionStatus status = trials ? trials->Collect(walk, *this, &legal, &endOfPlan, &failure)
        : walk.LegalCommands(&legal, &endOfPlan, &failure);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const auto legalNs = legalSpan.Stop();
    if (sections != nullptr) (*sections)[ENCODE_LEGAL_COMMANDS] += legalNs;
#endif
    if (status != DECISION_OK)
    {
        *reason = "legal commands: " + WalkFailureText(status, failure);
        return false;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    simulatorTiming::ElapsedSpan adapterSpan(adapterTotal);
#else
    STacticalStopScope stops(walk.Engagement().movement);
#endif
    return Encode(walk.Node(), legal, endOfPlan, state, reason, sections);
}

namespace {

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Splits one encoding into consecutive sections when the caller supplies counters.
class EncodeSectionTimer
{
public:
    // Leaves the clock idle until the first section.
    explicit EncodeSectionTimer(EncodeSections* sections) : sections_(sections) {}
    // Closes the current section, including on an early return.
    ~EncodeSectionTimer() { Next(ENCODE_SECTION_COUNT); }
    // Uses the same boundary for the end of one section and the start of the next.
    void Next(EncodeSection next)
    {
        if (sections_ == nullptr) return;
        const auto now = simulatorTiming::MonotonicNs();
        if (current_ != ENCODE_SECTION_COUNT) (*sections_)[current_] += now - started_;
        started_ = now;
        current_ = next;
    }

private:
    EncodeSections* sections_;
    EncodeSection current_ = ENCODE_SECTION_COUNT;
    std::uint64_t started_ = 0;
};
#else
// The shared section boundaries cost nothing outside simulator profiling.
struct EncodeSectionTimer
{
    // Ignore profiling counters on the live host.
    explicit EncodeSectionTimer(EncodeSections*) {}
    // Skip clock reads.
    void Next(EncodeSection) {}
};
#endif

// Turns the search-only preference gates off for one encoding and restores the caller's value,
// the setting the walk's validator runs under. ScoreAttackDamage then never stops before its damage
// fields (the melee city "too early" gate), and root reach updates leave the safe-plot count empty,
// which turns off the voluntary and suicide attack cancels. Damage arithmetic is unchanged.
struct PreferenceGateScope
{
    int previous;
    // Turns the gates off.
    PreferenceGateScope() : previous(gVoxPolicyExpansion) { gVoxPolicyExpansion = 1; }
    // Restores the caller's gate state.
    ~PreferenceGateScope() { gVoxPolicyExpansion = previous; }
};

// Clamps a native integer into an unsigned column of the given maximum.
template <typename T> T ClampUnsigned(long long value, long long maximum)
{
    return static_cast<T>(std::max(0LL, std::min(maximum, value)));
}

// Clamps a native integer into a signed sixteen-bit column.
i16 ClampI16(long long value)
{
    return static_cast<i16>(std::max(static_cast<long long>(SHRT_MIN), std::min(static_cast<long long>(SHRT_MAX), value)));
}

// Clamps a native integer into a signed eight-bit column.
i8 ClampI8(long long value)
{
    return static_cast<i8>(std::max(static_cast<long long>(SCHAR_MIN), std::min(static_cast<long long>(SCHAR_MAX), value)));
}

// Returns the chance in percent that a unit with the capture ability takes a unit it defeats: its fixed chance, or in
// VP 100 for the surrounding rule, which the board decides. 0 without the ability.
u8 CaptureChance(const CvUnit& unit)
{
    if (!unit.IsCaptureDefeatedEnemy()) return 0;
    const int fixed = unit.GetCaptureDefeatedEnemyChance();
    return ClampUnsigned<u8>(fixed > 0 ? fixed : (MOD_BALANCE_VP ? 100 : 0), 100);
}

// Returns the categorical code of a native id: 1 for none, 2 + id otherwise.
u8 CategoryCode(int nativeId)
{
    return nativeId < 0 ? 1 : ClampUnsigned<u8>(2LL + nativeId, 255);
}

// The plan-set rule names aircraft by their domain code, outside the simulator.
static_assert(2 + DOMAIN_AIR == kAirDomainCode, "kAirDomainCode must be the category code of DOMAIN_AIR");

// Returns the hex distance of an axial offset, as native hexDistance computes it.
int AxialDistance(int dq, int dr)
{
    return hexDistance(dq, dr);
}

// Computes the local axial coordinates of a plot against the anchor, wrapped like plotDistance.
void LocalCoordinates(const CvPlot& plot, const CvPlot& anchor, i16* q, i16* r)
{
    const CvMap& map = GC.getMap();
    const int dq = xToHexspaceX(plot.getX(), plot.getY()) - xToHexspaceX(anchor.getX(), anchor.getY());
    const int dr = plot.getY() - anchor.getY();
    *q = static_cast<i16>(wrapCoordDifference(dq, static_cast<uint>(map.getGridWidth()), map.isWrapX()));
    *r = static_cast<i16>(wrapCoordDifference(dr, static_cast<uint>(map.getGridHeight()), map.isWrapY()));
}

// Returns the plots whose local coordinates are stored, walking the tiles in token order. Native
// plotDistance wraps each axis difference to at most half the range, while local coordinates are
// wrapped once around the anchor, so placed tiles must span at most half the width along q and q + r
// when the map wraps east to west. Across the north to south seam native plotDistance is not a hex
// distance at all: it wraps the row difference but builds its third axis from the unwrapped one. So
// on a map that wraps north to south, a tile whose r wrapped is never placed, and placed tiles span at
// most half the height along r. A tile is placed when it lies within the position radius of the
// anchor and keeps every tile placed before it within these limits, so every pair of placed tiles
// agrees with plotDistance and nearer tiles come first.
std::set<i32> PlacedPlots(const std::vector<i32>& order, const std::map<i32, std::pair<i16, i16> >& coordinates,
    const std::set<i32>& rowWrapped)
{
    const CvMap& map = GC.getMap();
    int low[3] = { INT_MAX, INT_MAX, INT_MAX };
    int high[3] = { INT_MIN, INT_MIN, INT_MIN };
    std::set<i32> placed;
    for (size_t index = 0; index < order.size(); ++index)
    {
        if (rowWrapped.count(order[index]) != 0) continue;
        const std::pair<i16, i16>& tile = coordinates.find(order[index])->second;
        if (AxialDistance(tile.first, tile.second) > kPositionRadius) continue;
        const int axes[3] = { tile.first, tile.second, tile.first + tile.second };
        int lower[3];
        int upper[3];
        for (int axis = 0; axis < 3; ++axis)
        {
            lower[axis] = std::min(low[axis], axes[axis]);
            upper[axis] = std::max(high[axis], axes[axis]);
        }
        if (map.isWrapX() && (2 * (upper[0] - lower[0]) > map.getGridWidth() || 2 * (upper[2] - lower[2]) > map.getGridWidth()))
            continue;
        if (map.isWrapY() && 2 * (upper[1] - lower[1]) > map.getGridHeight()) continue;
        std::copy(lower, lower + 3, low);
        std::copy(upper, upper + 3, high);
        placed.insert(order[index]);
    }
    return placed;
}

// Adds every plot within a radius of a center through native ring iteration.
void AddPlotsWithin(const CvPlot* center, int radius, std::set<i32>* plots)
{
    if (center == 0) return;
    radius = std::max(0, std::min(kMaxRingRadius, radius));
    for (int index = 0; index < RING_PLOTS[radius]; ++index)
    {
        const CvPlot* plot = iterateRingPlots(center, index);
        if (plot != 0) plots->insert(plot->GetPlotIndex());
    }
}

// Collects major war signals from the actor's staged diplomacy, then includes their teams, vassals and
// allied city-states. Friends are removed before team expansion so our master cannot implicate its vassals.
std::set<i8> PresumedPlayers(const ActorRelations& world, i8 player, const std::set<i8>& friends)
{
    std::set<i8> presumed;
    const CvPlayerAI& self = GET_PLAYER(static_cast<PlayerTypes>(player));
    if (self.isMinorCiv()) return presumed;
    const CvDiplomacyAI* diplomacy = self.GetDiplomacyAI();
    std::set<i8> presumedTeams;
    for (i8 opponent : world.opponents)
    {
        if (!world.teams.count(opponent) || friends.count(opponent)) continue;
        const PlayerTypes id = static_cast<PlayerTypes>(opponent);
        const CvPlayerAI& other = GET_PLAYER(id);
        if (other.isMinorCiv() || other.getTeam() == self.getTeam()) continue;
        const CivApproachTypes visible = diplomacy->GetVisibleApproachTowardsUs(id);
        if (diplomacy->GetCivApproach(id) == CIV_APPROACH_WAR || diplomacy->IsArmyInPlaceForAttack(id) ||
            visible == CIV_APPROACH_WAR || visible == CIV_APPROACH_HOSTILE ||
            diplomacy->GetMilitaryAggressivePosture(id) >= AGGRESSIVE_POSTURE_MEDIUM)
            presumedTeams.insert(static_cast<i8>(other.getTeam()));
    }
    std::set<i8> teams = presumedTeams;
    for (const auto& team : world.masters)
        if (presumedTeams.count(team.second)) teams.insert(team.first);
    for (const auto& other : world.teams)
    {
        const i8 team = other.second;
        if (team != self.getTeam() && !friends.count(other.first) && teams.count(team))
            presumed.insert(other.first);
    }
    for (const auto& minor : world.minorAllies)
    {
        if (world.teams.count(minor.first) && world.teams.at(minor.first) != self.getTeam() &&
            friends.count(minor.first) == 0 && presumed.count(minor.second) != 0)
            presumed.insert(minor.first);
    }
    return presumed;
}

// Returns the actor's relation: self, teammate, barbarian, war, friend, presumed, then peace.
u8 RelationOf(i8 acting, int other, const std::set<i8>& friends, const std::set<i8>& presumed)
{
    if (other < 0 || other >= MAX_PLAYERS) return REL_NONE;
    if (other == acting) return REL_SELF;
    const CvPlayerAI& self = GET_PLAYER(static_cast<PlayerTypes>(acting));
    const CvPlayerAI& them = GET_PLAYER(static_cast<PlayerTypes>(other));
    if (them.getTeam() == self.getTeam()) return REL_TEAMMATE;
    if (them.isBarbarian()) return REL_BARBARIAN;
    if (self.IsAtWarWith(static_cast<PlayerTypes>(other))) return them.isMinorCiv() ? REL_WAR_MINOR : REL_WAR_MAJOR;
    if (friends.count(static_cast<i8>(other)) != 0) return REL_FRIEND;
    if (presumed.count(static_cast<i8>(other)) != 0) return REL_PRESUMED;
    return them.isMinorCiv() ? REL_PEACE_MINOR : REL_PEACE_MAJOR;
}

// Answers whether a city plot or one of its neighbors is revealed, the native memory rule for cities.
bool CityRevealed(TeamTypes team, const CvPlot& plot)
{
    if (KnownPlot(plot, team)) return true;
    for (int direction = 0; direction < NUM_DIRECTION_TYPES; ++direction)
    {
        const CvPlot* neighbor = plotDirection(plot.getX(), plot.getY(), static_cast<DirectionTypes>(direction));
        if (neighbor != 0 && KnownPlot(*neighbor, team)) return true;
    }
    return false;
}

// Answers whether a unit standing on a plot would be embarked there.
bool EmbarkedAt(const CvUnit& unit, const CvPlot& plot)
{
    if (&plot == unit.plot()) return unit.isEmbarked();
    return unit.getDomainType() == DOMAIN_LAND && plot.isWater() && !plot.isCity();
}

// Returns the heal credit the teacher gives a unit for ending its turn on a plot (ScorePlotForMove's
// A_FINISH_TEMP branch), with medics where the node has them and without the cap at missing hit points.
int HealCredit(const CvUnit& unit, const CvPlot& plot, int movesLeft, int maxMoves, const UnitRelocations& relocations)
{
    if (EmbarkedAt(unit, plot)) return 0;
    if (movesLeft == maxMoves)
        return unit.IsCannotHeal(false) ? 0 : std::max(0, unit.ActualHealRate(&plot, false, &relocations));
    if (unit.IsCannotHeal(true)) return 0;
    if (unit.isAlwaysHeal()) return std::max(0, unit.ActualHealRate(&plot, false, &relocations));
    return std::max(0, unit.GetFlatHealRate());
}

// Returns the units.abilities bits of one unit, from the native readers of its replayed promotions.
u16 AbilityBits(const CvUnit& unit)
{
    u16 bits = 0;
    if (!unit.GetPlaguesToInflict().empty()) bits |= ABILITY_INFLICTS_PLAGUE;
    if (unit.GetCityAttackPlunderModifier() > 0) bits |= ABILITY_PLUNDERS_CITIES;
    if (unit.getAOEDamageOnKill() > 0) bits |= ABILITY_DAMAGES_ADJACENT_ON_KILL;
    if (unit.IsPillageFortificationsOnKill()) bits |= ABILITY_DESTROYS_FORTIFICATIONS_ON_KILL;
    bool yields = unit.GetGoldenAgeValueFromKills() > 0;
    for (int yield = 0; yield < NUM_YIELD_TYPES && !yields; ++yield)
        yields = unit.getYieldFromKills(static_cast<YieldTypes>(yield)) > 0;
    if (yields) bits |= ABILITY_YIELDS_ON_KILL;
    if (unit.getAOEDamageOnPillage() > 0) bits |= ABILITY_DAMAGES_ADJACENT_ON_PILLAGE;
    if (unit.GetDamageAoEFortified() > 0) bits |= ABILITY_DAMAGES_ADJACENT_WHILE_FORTIFIED;
    if (unit.IsRangedFlankAttack()) bits |= ABILITY_RANGED_FLANK;
    return bits;
}

// Returns the gold a unit's pillage of a plot's improvement pays, averaged over native's roll in
// CvUnit::pillage. Native pays only on another team's plot, and nothing when the plot owner or its
// city makes pillage gainless.
double ExpectedPillageGold(const CvUnit& unit, const CvPlot& plot, const CvImprovementEntry& improvement)
{
    if (plot.getTeam() == unit.getTeam()) return 0.0;
    if (plot.getOwner() != NO_PLAYER)
    {
        if (GET_PLAYER(plot.getOwner()).isBorderGainlessPillage()) return 0.0;
        const CvCity* city = plot.getEffectiveOwningCity();
        if (city != 0 && city->IsLocalGainlessPillage()) return 0.0;
    }
    const int era = std::max(1, static_cast<int>(GET_PLAYER(unit.getOwner()).GetCurrentEra()));
    return AveragePillageGold(improvement, era, unit.getPillageChange());
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Answers whether the trade claim trace (VOX_SIMULATOR_TRADE_TRACE) is on, so the adapter collects its claims and
// actor plots only then.
bool TradeClaimTraceOn()
{
    static const bool on = std::getenv("VOX_SIMULATOR_TRADE_TRACE") != 0 && *std::getenv("VOX_SIMULATOR_TRADE_TRACE") != '\0';
    return on;
}
#endif

// Returns the plot a unit without node stats was last placed on by its own assignments.
i32 LastAssignedPlot(const CvTacticalPosition& node, int unitId, i32 fallback)
{
    const STacticalAssignment* latest = node.getLatestAssignment(unitId);
    if (latest == 0) return fallback;
    if (IsAttackMove(latest->eAssignmentType) && latest->eAssignmentType != A_MELEEKILL) return latest->iFromPlotIndex;
    return latest->iToPlotIndex;
}

// Returns the plot of one of our units the node tracks. An aircraft aboard our ship is where the ship is, since the
// search moves only the aircraft that can still act along with it. A plan never rebases aircraft.
i32 ActorPlot(const CvTacticalPosition& node, const CvUnit& unit, const SUnitStats& stats)
{
    const CvUnit* ship = unit.getTransportUnit();
    const SUnitStats* shipStats = ship != 0 && ship->getOwner() == unit.getOwner() ? node.GetUnitStats(ship->GetID()) : 0;
    return shipStats != 0 ? shipStats->iPlotIndex : stats.iPlotIndex;
}

// Answers whether an assignment type ends with its unit standing on its destination plot: a move of any kind, a
// melee kill that advances, or a civilian capture.
bool EntersPlot(eUnitAssignmentType type)
{
    return type == A_MOVE || type == A_MOVE_FORCED || type == A_MOVE_SWAP || type == A_MOVE_SWAP_REVERSE ||
        type == A_MOVE_DOUBLE || type == A_MELEEKILL || type == A_CAPTURE;
}

// A plan can earn a barbarian camp's entry gold only once.
std::set<i32> SpentPlots(const CvTacticalPosition& node)
{
    std::set<i32> spent;
    for (const STacticalAssignment& assignment : node.getAssignments())
        if (EntersPlot(assignment.eAssignmentType)) spent.insert(assignment.iToPlotIndex);
    return spent;
}

// Only revealed camps pay combat gold on entry.
bool EntryRewardPlot(const CvPlot& plot, TeamTypes team)
{
    return plot.getRevealedImprovementType(team) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT);
}

// Returns the speculative damage the node's plan dealt to one enemy city: an assignment attacked that city ID on
// its plot. City IDs are unique only per owner, so the plot tells owners apart.
int CityDamageAt(const CvTacticalPosition& node, int cityId, i32 plot)
{
    const std::vector<STacticalAssignment>& assignments = node.getAssignments();
    for (size_t index = 0; index < assignments.size(); ++index)
        if (assignments[index].iDamagedCityId == cityId && assignments[index].iToPlotIndex == plot)
            return node.GetCityDamage(cityId);
    return 0;
}

// Returns the plot of every step a route's unit takes in its owner's next native trade movement, in step order, as
// SimulatorBranch::ExecuteActorTradeMoves steps it when no unit plunders it on the way: the route's native movement
// speed, turnarounds included, stopping once its last circuit completes.
std::vector<i32> NextStepPlots(const TradeConnection& route)
{
    std::vector<i32> plots;
    const int moves = route.GetMovementSpeed();
    int location = route.m_iTradeUnitLocationIndex;
    bool forward = route.m_bTradeUnitMovingForward;
    int completed = route.m_iCircuitsCompleted;
    for (int move = 0; move < moves && completed < route.m_iCircuitsToComplete; ++move)
    {
        if (CvGameTrade::StepTradeUnitLocation(location, forward, static_cast<int>(route.m_aPlotList.size()))) ++completed;
        const auto& point = route.m_aPlotList[location];
        const CvPlot* plot = GC.getMap().plot(point.m_iX, point.m_iY);
        if (!plot) break;
        plots.push_back(plot->GetPlotIndex());
    }
    return plots;
}

// Returns the plot of every city whose capture cancels a route, as native ClearAllCityTradeRoutes with transits does:
// its origin and destination, and for a sea route every city on its path.
std::vector<i32> RouteCutPlots(const TradeConnection& route)
{
    std::vector<i32> plots;
    const CvCity* origin = GET_PLAYER(route.m_eOriginOwner).getCity(route.m_iOriginID);
    const CvCity* dest = GET_PLAYER(route.m_eDestOwner).getCity(route.m_iDestID);
    if (origin) plots.push_back(origin->plot()->GetPlotIndex());
    if (dest) plots.push_back(dest->plot()->GetPlotIndex());
    if (route.m_eDomain != DOMAIN_SEA) return plots;
    for (size_t step = 0; step < route.m_aPlotList.size(); ++step)
    {
        const auto& point = route.m_aPlotList[step];
        const CvPlot* plot = GC.getMap().plot(point.m_iX, point.m_iY);
        if (plot && plot->isCity()) plots.push_back(plot->GetPlotIndex());
    }
    return plots;
}

// Orders tile plots by hex distance to the anchor, then r, then q.
struct TileOrder
{
    const std::map<i32, std::pair<i16, i16> >* coordinates;
    // Compares two plots by their local coordinates.
    bool operator()(i32 left, i32 right) const
    {
        const std::pair<i16, i16>& a = coordinates->find(left)->second;
        const std::pair<i16, i16>& b = coordinates->find(right)->second;
        const int da = AxialDistance(a.first, a.second);
        const int db = AxialDistance(b.first, b.second);
        if (da != db) return da < db;
        if (a.second != b.second) return a.second < b.second;
        return a.first < b.first;
    }
};

} // namespace

// Answers whether the unit, ending its turn on the plot, plunders a route of the team when the caravan steps there. It
// runs the DLL's CanPlunderTradeStep, so tokens and native search share one rule.
bool PlundersTradeStep(const CvUnit& unit, const CvPlot& plot, TeamTypes routeTeam)
{
    return ::CanPlunderTradeStep(&unit, &plot, routeTeam);
}

// Creates an empty request with neutral flavors and every command family allowed.
AdapterRequest::AdapterRequest() : targetPlotIndex(-1), targetNativeSelected(false), march(0), returnToStart(false),
    actionFamilies(POLICY_ACTION_ALL), kind(TOKEN_PARENT_NONE), parentId(-1)
{
    InitializeNeutralMilitaryFlavors(flavors);
}

// Builds the adapter request from the staged context's applied request. A runtime request trusts its
// own native-selected mark; a recorded decision request came from the native caller.
AdapterRequest RequestFromContext(const PolicyContext& context, u32 actionFamilies)
{
    AdapterRequest request;
    request.participants = context.RequestParticipants();
    request.targetPlotIndex = context.RequestTargetPlotIndex();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    request.targetNativeSelected = context.HasRuntimeRequest() ? context.RequestTargetNativeSelected()
        : context.HasAppliedRequest() && context.RequestDecisionId() != kVoxRlSyncOnlyDecisionId;
#else
    request.targetNativeSelected = true;
#endif
    // Gather and Reinforce march an army toward a waypoint, and Withdraw marches toward the retreat target.
    const u8 purpose = context.RequestSearchPurpose();
    request.march = purpose == kSearchIntentWithdraw ? 2
        : purpose == kSearchIntentGather || purpose == kSearchIntentReinforce ? 1 : 0;
    request.returnToStart = context.RequestReturnToStartPositions();
    request.actionFamilies = actionFamilies;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    std::memcpy(request.flavors, context.RequestMilitaryFlavors(), sizeof(request.flavors));
    const u8 parentKind = context.RequestParentKind();
    request.parentId = context.RequestParentId();
    const bool operation = parentKind == REQUEST_PARENT_OPERATION;
    const bool zone = parentKind == REQUEST_PARENT_ZONE;
#else
    for (int slot = 0; slot < kMilitaryFlavorCount; ++slot)
        request.flavors[slot] = static_cast<u8>(context.flavors.iFlavor[slot]);
    const bool operation = context.operationId >= 0;
    const bool zone = context.battlefieldZoneId != 0 && context.battlefieldZoneId != -1;
    request.parentId = operation ? context.operationId : zone ? context.battlefieldZoneId : -1;
#endif
    if (operation) request.kind = TOKEN_PARENT_OPERATION;
    else if (zone)
        request.kind = FieldZone(context, request.parentId) ? TOKEN_PARENT_FIELD :
            request.parentId < 0 ? TOKEN_PARENT_WATER_ZONE : TOKEN_PARENT_LAND_ZONE;
    return request;
}

// A zone without a city record is a field: a flood-filled stretch between city zones, or a zone whose city is gone.
bool FieldZone(const PolicyContext& context, i32 zoneId)
{
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const ZoneRecord* zone = context.FindZoneRecord(zoneId);
    return zone != 0 && zone->cityId < 0;
#else
    const auto* map = GET_PLAYER(context.Player()).GetTacticalAI()->GetTacticalAnalysisMap();
    const auto* zone = map->GetZoneByIDWithoutRefresh(zoneId);
    return zone && !zone->GetZoneCity();
#endif
}

// Returns the request's target plot when its location is known to the acting player, else null.
static const CvPlot* KnownTarget(const PolicyContext& staged, const AdapterRequest& request)
{
    const CvPlot* target = request.targetPlotIndex >= 0 ? GC.getMap().plotByIndex(request.targetPlotIndex) : 0;
    if (!target || request.targetNativeSelected) return target;
    return KnownPlot(*target, GET_PLAYER(static_cast<PlayerTypes>(staged.Player())).getTeam()) ? target : 0;
}

// Adds a participant's reach, widened by its attack range, or an aircraft's strike and sweep plots, and the
// plots it acts from where it stands.
void AddUnitArea(const PolicyContext& staged, const CvTacticalPosition& root, const CvUnit* unit,
    std::set<i32>* area, std::set<i32>* airTargets, std::set<i32>* start)
{
    std::set<i32>* own = start != 0 ? start : area;
    if (MOD_VOX_TACTICAL_AIR_SEARCH && unit->getDomainType() == DOMAIN_AIR)
    {
        own->insert(unit->plot()->GetPlotIndex());
        std::set<i32> struck;
        const std::vector<int> launches = TacticalAIHelpers::GetCargoLaunchPlots(unit, gTargetPlot);
        for (size_t launch = 0; launch < launches.size(); ++launch)
        {
            const CvPlot* base = GC.getMap().plotByIndex(launches[launch]);
            const std::vector<int> targets = TacticalAIHelpers::GetAirTargetPlots(unit, base, root);
            struck.insert(targets.begin(), targets.end());
            std::vector<std::pair<int, const CvUnit*> > sweeps;
            std::vector<int> unopposed;
            TacticalAIHelpers::GetAirSweepPlotLists(unit, base, root, sweeps, unopposed);
            for (size_t sweep = 0; sweep < sweeps.size(); ++sweep) struck.insert(sweeps[sweep].first);
            struck.insert(unopposed.begin(), unopposed.end());
        }
        area->insert(struck.begin(), struck.end());
        if (airTargets != 0) airTargets->insert(struck.begin(), struck.end());
        return;
    }
    const int attackRange = unit->IsCanAttackRanged() ? unit->GetRange() : 1;
    if (!InSearchArea(unit->plot()->GetPlotIndex(), unit->getDomainType())) AddPlotsWithin(unit->plot(), attackRange, own);
    std::set<i32> reached;
    SearchAreaReach(unit, &reached);
    for (std::set<i32>::const_iterator plot = reached.begin(); plot != reached.end(); ++plot)
        AddPlotsWithin(GC.getMap().plotByIndex(*plot), attackRange, area);
}

// Widens a zone's plots by the shared zone margin with the context's map distance.
void AddZoneArea(const PolicyContext& context, const std::set<i32>& zonePlots, std::set<i32>* area)
{
    for (std::set<i32>::const_iterator plot = zonePlots.begin(); plot != zonePlots.end(); ++plot)
    {
        AddPlotsWithin(context.FindPlot(*plot), kZoneAreaMargin, area);
    }
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Scoring can read detached worlds whose facades still describe another board.
std::vector<RosterUnit> BuildRoster(const PolicyContext& staged, i8 player,
    const std::vector<UnitRef>& participants, const std::set<i32>& area)
{
    const std::set<UnitRef> admitted(participants.begin(), participants.end());
    std::vector<RosterUnit> roster;
    for (const UnitRecord& unit : staged.World().units)
    {
        if (unit.owner != player || unit.delayedDeath()) continue;
        const UnitRef ref{ unit.owner, unit.id };
        const bool participant = admitted.count(ref) != 0;
        if (participant || (area.count(unit.plotIndex) != 0 && staged.UnitIsMilitary(unit)))
            roster.push_back({ ref, UnitLineageKey(unit), participant });
    }
    return roster;
}
#endif

// Current IDs price the living roster. The staged host also maps them to scoring lineages.
static std::set<UnitRef> CurrentRoster(i8 player, const std::vector<UnitRef>& participants, const std::set<i32>& area)
{
    std::set<UnitRef> roster;
    for (const UnitRef& ref : participants)
        if (!ActorUnit(ref)->isDelayedDeath()) roster.insert(ref);
    const CvPlayerAI& acting = GET_PLAYER(static_cast<PlayerTypes>(player));
    int index = 0;
    for (const CvUnit* unit = acting.firstUnit(&index); unit; unit = acting.nextUnit(&index))
    {
        if (unit->isDelayedDeath() || !unit->plot() || !area.count(unit->plot()->GetPlotIndex())) continue;
        const CvUnitEntry& type = unit->getUnitInfo();
        if (type.GetCombat() > 0 || type.GetRangedCombat() > 0)
            roster.insert(UnitRef{ player, unit->GetID() });
    }
    return roster;
}

// Builds the participants' areas and target ring, then the area selected by the request's parent.
RequestPlots BuildRequestPlots(const PolicyContext& staged, const CvTacticalPosition& root,
    const std::vector<const CvUnit*>& participants, const AdapterRequest& request)
{
    RequestPlots plots;
    for (size_t index = 0; index < participants.size(); ++index)
        AddUnitArea(staged, root, participants[index], &plots.core, &plots.airTargets, &plots.farOwn);
    const CvPlot* target = KnownTarget(staged, request);
    if (target != 0)
    {
        int nearest = INT_MAX;
        for (std::set<i32>::const_iterator plot = plots.core.begin(); plot != plots.core.end(); ++plot)
            nearest = std::min(nearest, plotDistance(*GC.getMap().plotByIndex(*plot), *target));
        if (nearest <= kTargetCoreDistance) AddPlotsWithin(target, kTargetRingRadius, &plots.targetArea);
    }
    if (request.kind == TOKEN_PARENT_LAND_ZONE || request.kind == TOKEN_PARENT_WATER_ZONE)
    {
        plots.area = plots.core;
        std::set<i32> zonePlots;
        const CvTacticalAnalysisMap* map = GET_PLAYER(static_cast<PlayerTypes>(staged.Player()))
            .GetTacticalAI()->GetTacticalAnalysisMap();
        for (int index = 0; index < GC.getMap().numPlots(); ++index)
            if (map->GetDominanceZoneIDWithoutRefresh(index) == request.parentId) zonePlots.insert(index);
        AddZoneArea(staged, zonePlots, &plots.area);
    }
    else if (request.kind == TOKEN_PARENT_FIELD || request.kind == TOKEN_PARENT_OPERATION)
    {
        // A participant outside the search area adds nothing, like its attack ring in a zone with a city: its
        // roster losses still count, but the ground and cities around it do not.
        for (size_t index = 0; index < participants.size(); ++index)
        {
            const CvUnit* unit = participants[index];
            if (unit->getDomainType() == DOMAIN_AIR || !InSearchArea(unit->plot()->GetPlotIndex(), unit->getDomainType())) continue;
            AddPlotsWithin(unit->plot(), kZoneAreaMargin, &plots.area);
        }
        plots.area.insert(plots.targetArea.begin(), plots.targetArea.end());
    }
    return plots;
}

// Creates an empty encoding.
RootEncoding::RootEncoding()
{
    std::memset(&decision, 0, sizeof(decision));
    decision.target_tile = -1;
    map.cropTileCount = 0;
    map.unplacedTiles = 0;
    map.anchorPlot = -1;
}

// Joins the values with semicolons, naming an empty list.
std::string RecordedList(const std::vector<i32>& values)
{
    if (values.empty()) return "empty";
    std::ostringstream list;
    list.imbue(std::locale::classic());
    for (size_t index = 0; index < values.size(); ++index)
    {
        if (index != 0) list << ';';
        list << values[index];
    }
    return list.str();
}

// Reads the region bits in plot order, which the tile map already keeps.
std::string RequestAreaField(const RootEncoding& root)
{
    if (root.decision.parent_kind == TOKEN_PARENT_NONE) return std::string();
    std::vector<i32> plots;
    for (std::map<i32, i16>::const_iterator tile = root.map.tileByPlot.begin(); tile != root.map.tileByPlot.end(); ++tile)
        if (root.state.tiles[tile->second].flags & TILE_REGION) plots.push_back(tile->first);
    return RecordedList(plots);
}

// Returns the tile token of a plot, or -1.
i16 TokenMap::TileOf(i32 plotIndex) const
{
    const std::map<i32, i16>::const_iterator found = tileByPlot.find(plotIndex);
    return found == tileByPlot.end() ? -1 : found->second;
}

// Returns the unit token of a unit, or -1.
i16 TokenMap::UnitOf(const UnitRef& unit) const
{
    const std::map<UnitRef, i16>::const_iterator found = unitByRef.find(unit);
    return found == unitByRef.end() ? -1 : found->second;
}

// Returns the city token of a city, or -1.
i16 TokenMap::CityOf(const CityRef& city) const
{
    const std::map<CityRef, i16>::const_iterator found = cityByRef.find(city);
    return found == cityByRef.end() ? -1 : found->second;
}

// Creates an adapter with no decision.
LocalTokenAdapter::LocalTokenAdapter() : context_(0), player_(-1), team_(-1), typicalWorth_(0.0), goldScale_(0.0),
    root_(0)
{
    std::memset(&decision_, 0, sizeof(decision_));
}

// Selects the tokens of one decision: the boundary view, the crop, the entity, side and context
// tokens, their order, and the root-frozen economic values.
bool LocalTokenAdapter::Begin(const PolicyContext& staged, const CvTacticalPosition& root, const AdapterRequest& request,
    std::string* reason)
{
    std::string ignored;
    std::string& why = reason != 0 ? *reason : ignored;
    context_ = &staged;
    player_ = static_cast<i8>(staged.Player());
    root_ = &root;
    planGold_.clear();
    stepGold_.clear();
    interceptGold_.clear();
    interceptions_.clear();
    capturedCities_.clear();
    conditions_.clear();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    tradeClaims_.clear();
    actorPlots_.clear();
#endif
    routes_.clear();
    stepOccupants_.clear();
    map_ = TokenMap();
    tiles_.clear();
    units_.clear();
    cities_.clear();
    sides_.clear();
    adjacencyModifiers_.clear();
    damageClasses_.clear();
    // Neighborhood records list aura providers per board, so a new board starts without them.
    gTactPosStorage.getNeighborhoodCache().clear();
    reachRows_.clear();
    exposureRows_.clear();
    exposureDamage_.clear();
    exposureDestroyed_.clear();
    exposureCaptured_.clear();
    exposurePlanned_.clear();
    coverage_.clear();
    if (player_ < 0 || player_ >= MAX_PLAYERS)
    {
        why = "local-tokens-no-player";
        return false;
    }
    // Every movement value of this decision divides by it, so a value the column cannot hold is refused.
    const int denominator = GD_INT_GET(MOVE_DENOMINATOR);
    if (denominator < 1 || denominator > 65535)
    {
        why = "local-tokens-move-denominator";
        return false;
    }
    team_ = static_cast<i8>(GET_PLAYER(static_cast<PlayerTypes>(player_)).getTeam());
    const TeamTypes team = static_cast<TeamTypes>(team_);
    // The grade's friends: a scored request takes its reference's checkpoint set, so relation codes decide the
    // grade's sides exactly; otherwise the same rule runs on the staged world.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const GradeReference* scoringReference = request.markers != 0 && request.markers->reference != 0 &&
        request.markers->reference->evaluatedPlayer == player_ ? request.markers->reference : 0;
    ActorRelations relations = ReadRelations(staged.World());
    for (const auto& row : staged.World().playerRelations)
        if (row.player == player_) relations.opponents.insert(row.otherPlayer);
    friends_ = scoringReference ? scoringReference->friends : relations.Friends(player_);
#else
    ActorRelations relations;
    for (int index = 0; index < MAX_PLAYERS; ++index)
    {
        const CvPlayerAI& other = GET_PLAYER(static_cast<PlayerTypes>(index));
        if (!other.isAlive() && index != BARBARIAN_PLAYER) continue;
        relations.teams[index] = other.getTeam();
        relations.masters[other.getTeam()] = GET_TEAM(other.getTeam()).GetMaster();
        if (other.isMinorCiv()) relations.minorAllies[index] = other.GetMinorCivAI()->GetAlly();
        if (index < MAX_CIV_PLAYERS && index != player_) relations.opponents.insert(index);
    }
    friends_ = relations.Friends(player_);
#endif
    presumed_ = PresumedPlayers(relations, player_, friends_);

    // Participants in native order.
    std::vector<const CvUnit*> participants;
    for (size_t index = 0; index < request.participants.size(); ++index)
    {
        const UnitRef& ref = request.participants[index];
        const CvUnit* unit = ref.owner == player_ ? ActorUnit(ref) : 0;
        if (unit == 0 || unit->plot() == 0)
        {
            why = "local-tokens-participant-unavailable";
            return false;
        }
        participants.push_back(unit);
    }
    if (participants.empty())
    {
        why = "local-tokens-no-participant";
        return false;
    }

    // Coordinate anchor: the target when the boundary allows its location, else the first participant
    // standing in the search area, so the position radius centers on the battle rather than on a
    // reserve that reaches in from afar; the first participant when none stands there. With the air
    // search an aircraft anchors only when no other participant can, since its base can be far away.
    const CvPlot* target = KnownTarget(staged, request);
    const bool targetKnown = target != 0;
    const auto airborne = [](const CvUnit* unit) { return MOD_VOX_TACTICAL_AIR_SEARCH && unit->getDomainType() == DOMAIN_AIR; };
    const CvPlot* anchor = participants[0]->plot();
    for (size_t index = participants.size(); index-- > 0;)
        if (!airborne(participants[index])) anchor = participants[index]->plot();
    for (size_t index = participants.size(); index-- > 0;)
        if (!airborne(participants[index]) &&
            InSearchArea(participants[index]->plot()->GetPlotIndex(), participants[index]->getDomainType()))
            anchor = participants[index]->plot();
    if (targetKnown) anchor = target;
    map_.anchorPlot = anchor->GetPlotIndex();

    // Token crop: search area reach plus attack range, the request area, the target area, and the margin. Reach comes
    // from the walks node walk admission reads, kept to the native search area; native reach prunes
    // the rest, so they never hold a reach row, a legal move, or a teacher command. The native walk's
    // reach rows and the exposure rows on them need its plots in the core; the search's cached reach
    // is only filled once the root's children are generated, after token selection. The walk has
    // already set the target distances, flooded or straight-line, the way native search reads them.
    // A participant's own plot outside the area is pruned from reach the same way, but native search
    // can still attack from it, so it joins the core with its attack ring and no margin. An aircraft
    // with the air search strikes only the position's targets, so its base and its air targets join
    // the core in place of a ring as wide as its range. The request area (BuildRequestPlots), which the region
    // bit marks, joins the crop with its margin, so a city zone's plots and an operation's participant plots are
    // always on the board.
    RequestPlots plots = BuildRequestPlots(staged, root, participants, request);
    std::set<i32>& core = plots.core;
    const std::set<i32>& farOwn = plots.farOwn;
    const std::set<i32>& airTargets = plots.airTargets;
    const std::set<i32>& region = plots.area;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const bool labeled = request.markers && request.markers->labelGoldScale.has_value();
    labeledGround_ = labeled;
    labelGroundStakes_ = labeled ? request.markers->labelGroundStakes : std::map<i32, double>();
    std::set<UnitRef> roster;
    std::set<UnitRef> rosterLineages;
    if (labeled) rosterLineages = request.markers->rosterLineages;
    else
    {
        roster = CurrentRoster(player_, request.participants, region);
        // The staged ground divisor counts distinct lineages even when several current IDs share one.
        for (const UnitRef& ref : roster)
            rosterLineages.insert(UnitLineageKey(*ActorUnit(ref)->BoundRecord()));
    }
#else
    const bool labeled = false;
    const auto roster = CurrentRoster(player_, request.participants, region);
    const auto& rosterLineages = roster;
#endif
    std::set<i32> crop = core;
    crop.insert(plots.targetArea.begin(), plots.targetArea.end());
    crop.insert(region.begin(), region.end());
    {
        const std::set<i32> inner = crop;
        for (std::set<i32>::const_iterator plot = inner.begin(); plot != inner.end(); ++plot)
            AddPlotsWithin(GC.getMap().plotByIndex(*plot), kMarginRadius, &crop);
    }
    core.insert(farOwn.begin(), farOwn.end());
    crop.insert(farOwn.begin(), farOwn.end());

    // Knowledge boundary and entity token selection.
    std::map<UnitRef, bool> unitRemembered;
    std::map<CityRef, bool> cityRemembered;
    std::set<i32> contextPlots;
    // Exposure rows exist only at core plots (participant reach and melee targets) and at the plots
    // of owned units and cities, so danger sources come from those plots alone.
    std::set<i32> exposed = core;
    CvPlayerAI& acting = GET_PLAYER(static_cast<PlayerTypes>(player_));
    int ownedIndex = 0;
    for (const CvUnit* unit = acting.firstUnit(&ownedIndex); unit; unit = acting.nextUnit(&ownedIndex))
    {
        if (unit->isDelayedDeath() || !unit->plot()) continue;
        const i32 plot = unit->plot()->GetPlotIndex();
        if (!crop.count(plot)) continue;
        unitRemembered[UnitRef{ player_, unit->GetID() }] = false;
        exposed.insert(plot);
    }
    for (int index : crop)
    {
        const CvPlot* plot = staged.FindPlot(index);
        if (!plot || !plot->isVisible(team, false)) continue;
        for (int n = 0; n < plot->getNumUnits(); ++n)
        {
            const CvUnit* unit = plot->getUnitByIndex(n);
            if (unit && unit->getOwner() != player_ && VisibleUnit(*unit, team))
                unitRemembered[UnitRef{ static_cast<i8>(unit->getOwner()), unit->GetID() }] = false;
        }
    }
    // Trade routes: our own and those of a team at war with ours whose caravan the acting team sees, unless a
    // corporation protects them. A route shows when a step of its owner's next trade movement lands on a revealed
    // crop plot. Its caravan becomes a token, with a context tile off the crop, and our own route's shown steps are
    // exposed plots, so the units that could take the route there become danger source tokens.
    struct PendingRoute
    {
        UnitRef caravan;
        bool own;
        TeamTypes team;
        DomainTypes domain;
        std::vector<i32> cutPlots;
        std::vector<i32> plots;
        i32 connection;
    };
    std::vector<PendingRoute> pendingRoutes;
    const CvGameTrade* trade = GC.getGame().GetGameTrade();
    const size_t routeCount = trade->GetNumTradeConnections();
    for (size_t index = 0; index < routeCount; ++index)
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        // Replay stores corporation protection on the connection, independent of search scoring.
        if (staged.World().tradeConnections[index].corporationInvulnerable()) continue;
#endif
        const TradeConnection& route = trade->GetTradeConnection(index);
        if (!route.isValid() || route.m_aPlotList.empty()) continue;
#ifndef VOX_SIMULATOR_GENERATED_HEADER
        const CorporationTypes corp = GET_PLAYER(route.m_eOriginOwner).GetCorporations()->GetFoundedCorporation();
        const auto* info = corp == NO_CORPORATION ? nullptr : GC.getCorporationInfo(corp);
        if (info && info->IsTradeRoutesInvulnerable()) continue;
#endif
        const bool own = route.m_eOriginOwner == player_;
        const TeamTypes routeTeam = GET_PLAYER(route.m_eOriginOwner).getTeam();
        if (!own && !GET_TEAM(team).isAtWar(routeTeam)) continue;
        const UnitRef caravan = { static_cast<i8>(route.m_eOriginOwner), route.m_unitID };
        const CvUnit* unit = ActorUnit(caravan);
        if (unit == 0 || unit->plot() == 0 || unit->isDelayedDeath() ||
            (!own && !VisibleUnit(*unit, team))) continue;
        const PendingRoute pending = { caravan, own, routeTeam, route.m_eDomain,
            RouteCutPlots(route), NextStepPlots(route), route.m_iID };
        bool shown = false;
        for (const i32 plot : pending.plots)
            if (crop.count(plot) != 0 && KnownPlot(*GC.getMap().plotByIndex(plot), team))
            {
                shown = true;
                if (own) exposed.insert(plot);
            }
        if (!shown) continue;
        unitRemembered[caravan] = false;
        pendingRoutes.push_back(pending);
    }
    for (std::set<i32>::const_iterator plot = crop.begin(); plot != crop.end(); ++plot)
    {
        const CvPlot* facade = GC.getMap().plotByIndex(*plot);
        const CvCity* city = facade->getPlotCity();
        if (!city) continue;
        const CityRef ref{ static_cast<i8>(city->getOwner()), city->GetID() };
        if (ref.owner == player_ || CityRevealed(team, *facade))
            cityRemembered[ref] = ref.owner != player_ && !facade->isVisible(team, false);
        if (ref.owner == player_) exposed.insert(*plot);
    }
    std::vector<std::pair<u8, std::pair<i32, i32> > > sourceOrder;
    std::set<std::pair<u8, std::pair<i32, i32> > > sourceSeen;
    for (std::set<i32>::const_iterator plot = exposed.begin(); plot != exposed.end(); ++plot)
    {
        const CvDangerPlotContents* contents = ActorDanger(staged, static_cast<PlayerTypes>(player_), *plot);
        if (contents == 0) continue;
        for (const auto* sources : {&contents->m_apUnits, &contents->m_apCaptureUnits})
        {
            for (const auto& source : *sources)
            {
                const UnitRef ref = { static_cast<i8>(source.first), source.second };
                const CvUnit* unit = contents->GetAttacker(source.first, source.second);
                if (unit == 0 || unit->plot() == 0 || unit->isDelayedDeath()) continue;
                const bool remembered = !VisibleUnit(*unit, team);
                if (unitRemembered.count(ref) == 0) unitRemembered[ref] = remembered;
                const std::pair<u8, std::pair<i32, i32> > key(ENTITY_UNIT, std::make_pair(ref.owner, ref.id));
                if (sourceSeen.insert(key).second) sourceOrder.push_back(key);
            }
        }
        for (const auto& source : contents->m_apCities)
        {
            const CityRef ref = { static_cast<i8>(source.first), source.second };
            CvCity* city = ActorCity(ref);
            if (city == 0) continue;
            if (cityRemembered.count(ref) == 0)
                cityRemembered[ref] = !city->plot()->isVisible(team, false);
            const std::pair<u8, std::pair<i32, i32> > key(ENTITY_CITY, std::make_pair(ref.owner, ref.id));
            if (sourceSeen.insert(key).second) sourceOrder.push_back(key);
        }
    }
    // With the air search, every visible enemy interceptor in range of a plot an aircraft may strike or
    // sweep this turn is a token too, wherever it is based, so an attack option can link the one the plan
    // expects there after earlier strikes and sweeps.
    if (MOD_VOX_TACTICAL_AIR_SEARCH && !airTargets.empty())
    {
        const CvPlayerAI& self = GET_PLAYER(static_cast<PlayerTypes>(player_));
        for (const auto& owner : relations.teams)
        {
            const auto& other = GET_PLAYER(static_cast<PlayerTypes>(owner.first));
            if (!self.IsAtWarWith(other.GetID())) continue;
            int index = 0;
            for (const CvUnit* unit = other.firstUnit(&index); unit; unit = other.nextUnit(&index))
            {
                const UnitRef ref = { owner.first, unit->GetID() };
                if (!unit->plot() || !unit->canIntercept() ||
                    !VisibleUnit(*unit, team) || unitRemembered.count(ref) != 0) continue;
                for (std::set<i32>::const_iterator plot = airTargets.begin(); plot != airTargets.end(); ++plot)
                    if (plotDistance(*unit->plot(), *GC.getMap().plotByIndex(*plot)) <= unit->GetAirInterceptRange())
                    {
                        unitRemembered[ref] = false;
                        break;
                    }
            }
        }
    }
    {
        // Nearby fog hazards: enemy cities and revealed barbarian camps near the crop.
        std::set<i32> nearby;
        for (std::set<i32>::const_iterator plot = crop.begin(); plot != crop.end(); ++plot)
            AddPlotsWithin(GC.getMap().plotByIndex(*plot), kFogHazardRadius, &nearby);
        const CvPlayerAI& self = GET_PLAYER(static_cast<PlayerTypes>(player_));
        for (std::set<i32>::const_iterator plot = nearby.begin(); plot != nearby.end(); ++plot)
        {
            const CvPlot* facade = GC.getMap().plotByIndex(*plot);
            if (facade == 0) continue;
            const CvCity* city = facade->getPlotCity();
            if (city && self.IsAtWarWith(city->getOwner()) && CityRevealed(team, *facade))
                cityRemembered.emplace(CityRef{ static_cast<i8>(city->getOwner()), city->GetID() },
                    !facade->isVisible(team, false));
            if (KnownPlot(*facade, team) &&
                facade->getRevealedImprovementType(team) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT) && crop.count(*plot) == 0)
                contextPlots.insert(*plot);
        }
    }

    // Context tiles: entities outside the crop, and the target when it lies outside it.
    std::map<UnitRef, i32> unitPlots;
    for (std::map<UnitRef, bool>::const_iterator unit = unitRemembered.begin(); unit != unitRemembered.end(); ++unit)
    {
        const i32 plot = ActorUnit(unit->first)->plot()->GetPlotIndex();
        unitPlots[unit->first] = plot;
        if (crop.count(plot) == 0) contextPlots.insert(plot);
    }
    std::map<CityRef, i32> cityPlots;
    for (std::map<CityRef, bool>::const_iterator city = cityRemembered.begin(); city != cityRemembered.end(); ++city)
    {
        const i32 plot = ActorCity(city->first)->plot()->GetPlotIndex();
        cityPlots[city->first] = plot;
        if (crop.count(plot) == 0) contextPlots.insert(plot);
    }
    if (targetKnown && crop.count(target->GetPlotIndex()) == 0) contextPlots.insert(target->GetPlotIndex());

    // The reward view: every unit and city on a crop plot that the actor's tokens leave out, of any player, which
    // the acting team cannot see. The crop holds the request's area and its margin, so these tokens add no tiles,
    // and they follow the actor's, so the actor's view of the root is a prefix.
    std::map<UnitRef, i32> rewardUnitPlots;
    std::map<CityRef, i32> rewardCityPlots;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (request.markers != 0 && request.markers->rewardView)
    {
        const auto& records = staged.World().units;
        for (size_t index = 0; index < records.size(); ++index)
        {
            const UnitRecord& record = records[index];
            const UnitRef ref = { record.owner, record.id };
            if (crop.count(record.plotIndex) == 0 || record.delayedDeath() || unitPlots.count(ref) != 0) continue;
            const CvUnit* unit = ActorUnit(ref);
            if (unit != 0 && unit->plot() != 0) rewardUnitPlots[ref] = unit->plot()->GetPlotIndex();
        }
        for (std::set<i32>::const_iterator plot = crop.begin(); plot != crop.end(); ++plot)
        {
            const CityRef* city = staged.FindCityAtPlot(*plot);
            if (city != 0 && cityPlots.count(*city) == 0) rewardCityPlots[*city] = *plot;
        }
    }
#endif

    // Tile order: crop by distance to the anchor, then (r, q); context tiles after.
    std::map<i32, std::pair<i16, i16> > coordinates;
    std::vector<i32> cropOrder(crop.begin(), crop.end());
    std::vector<i32> contextOrder(contextPlots.begin(), contextPlots.end());
    std::set<i32> rowWrapped;
    for (size_t pass = 0; pass < 2; ++pass)
    {
        const std::vector<i32>& plots = pass == 0 ? cropOrder : contextOrder;
        for (size_t index = 0; index < plots.size(); ++index)
        {
            i16 q = 0;
            i16 r = 0;
            const CvPlot& plot = *GC.getMap().plotByIndex(plots[index]);
            LocalCoordinates(plot, *anchor, &q, &r);
            coordinates[plots[index]] = std::make_pair(q, r);
            if (r != plot.getY() - anchor->getY()) rowWrapped.insert(plots[index]);
        }
    }
    TileOrder order = { &coordinates };
    std::sort(cropOrder.begin(), cropOrder.end(), order);
    std::sort(contextOrder.begin(), contextOrder.end(), order);
    // A set wider than half a wrapped map has no flat layout that matches plotDistance, so the tiles
    // that would break the layout limit keep their tokens but store no coordinates.
    std::vector<i32> tileOrder(cropOrder);
    tileOrder.insert(tileOrder.end(), contextOrder.begin(), contextOrder.end());
    const std::set<i32> placed = PlacedPlots(tileOrder, coordinates, rowWrapped);
    map_.unplacedTiles = static_cast<i32>(tileOrder.size() - placed.size());
    std::set<i32> rootTactical;
    for (size_t index = 0; index < root.getTactPlots().size(); ++index)
        rootTactical.insert(root.getTactPlots()[index].getPlotIndex());
    for (size_t pass = 0; pass < 2; ++pass)
    {
        const std::vector<i32>& plots = pass == 0 ? cropOrder : contextOrder;
        for (size_t index = 0; index < plots.size(); ++index)
        {
            TileFacts facts;
            facts.plot = plots[index];
            facts.crop = pass == 0;
            facts.core = pass == 0 && core.count(plots[index]) != 0;
            facts.rootTactical = rootTactical.count(plots[index]) != 0;
            facts.region = region.count(plots[index]) != 0;
            facts.placed = placed.count(plots[index]) != 0;
            facts.q = facts.placed ? coordinates[plots[index]].first : 0;
            facts.r = facts.placed ? coordinates[plots[index]].second : 0;
            facts.revealed = KnownPlot(*GC.getMap().plotByIndex(plots[index]), team);
            facts.visible = GC.getMap().plotByIndex(plots[index])->isVisible(team, false);
            map_.tileByPlot[facts.plot] = static_cast<i16>(tiles_.size());
            map_.tilePlots.push_back(facts.plot);
            tiles_.push_back(facts);
        }
    }
    map_.cropTileCount = static_cast<i32>(cropOrder.size());

    // Sides: the acting player, then each owner by its first entity token, units before cities.
    std::map<i8, std::pair<i32, i32> > firstEntity;
    for (std::map<UnitRef, i32>::const_iterator unit = unitPlots.begin(); unit != unitPlots.end(); ++unit)
    {
        const std::pair<i32, i32> key(map_.TileOf(unit->second), 0);
        if (firstEntity.count(unit->first.owner) == 0 || key < firstEntity[unit->first.owner]) firstEntity[unit->first.owner] = key;
    }
    for (std::map<CityRef, i32>::const_iterator city = cityPlots.begin(); city != cityPlots.end(); ++city)
    {
        const std::pair<i32, i32> key(map_.TileOf(city->second), 1);
        if (firstEntity.count(city->first.owner) == 0 || key < firstEntity[city->first.owner]) firstEntity[city->first.owner] = key;
    }
    std::vector<std::pair<std::pair<i32, i32>, i8> > sideOrder;
    for (std::map<i8, std::pair<i32, i32> >::const_iterator side = firstEntity.begin(); side != firstEntity.end(); ++side)
        if (side->first != player_) sideOrder.push_back(std::make_pair(side->second, side->first));
    std::sort(sideOrder.begin(), sideOrder.end());
    map_.sidePlayers.push_back(player_);
    for (size_t index = 0; index < sideOrder.size(); ++index) map_.sidePlayers.push_back(sideOrder[index].second);
    const size_t actorSides = map_.sidePlayers.size();
    // Owners only the reward view's tokens show follow, by their first such token.
    std::map<i8, std::pair<i32, i32> > firstRewardEntity;
    for (std::map<UnitRef, i32>::const_iterator unit = rewardUnitPlots.begin(); unit != rewardUnitPlots.end(); ++unit)
    {
        const std::pair<i32, i32> key(map_.TileOf(unit->second), 0);
        if (firstRewardEntity.count(unit->first.owner) == 0 || key < firstRewardEntity[unit->first.owner])
            firstRewardEntity[unit->first.owner] = key;
    }
    for (std::map<CityRef, i32>::const_iterator city = rewardCityPlots.begin(); city != rewardCityPlots.end(); ++city)
    {
        const std::pair<i32, i32> key(map_.TileOf(city->second), 1);
        if (firstRewardEntity.count(city->first.owner) == 0 || key < firstRewardEntity[city->first.owner])
            firstRewardEntity[city->first.owner] = key;
    }
    std::vector<std::pair<std::pair<i32, i32>, i8> > rewardSideOrder;
    for (std::map<i8, std::pair<i32, i32> >::const_iterator side = firstRewardEntity.begin(); side != firstRewardEntity.end(); ++side)
        if (SideOf(side->first) < 0) rewardSideOrder.push_back(std::make_pair(side->second, side->first));
    std::sort(rewardSideOrder.begin(), rewardSideOrder.end());
    for (size_t index = 0; index < rewardSideOrder.size(); ++index) map_.sidePlayers.push_back(rewardSideOrder[index].second);
    for (size_t index = 0; index < map_.sidePlayers.size(); ++index)
    {
        SideRow row;
        row.rel = RelationOf(player_, map_.sidePlayers[index], friends_, presumed_);
        sides_.push_back(row);
    }

    // Economic references, frozen at the root. Every city value divides by the acting player's mean
    // city value, so all owners' cities share one scale. Every gold column divides by the gold scale, the
    // divisor of the tactical grade's treasury term, so gold reads in the target's unit. A scored request takes
    // the label's frozen scale. Unit prices and the unit base divide by the typical unit worth: the scoring
    // reference's frozen one for the evaluated player, else the current one.
    double workerCost = 0.0, unitBase = 0.0, goldPerValue = 0.0;
    std::map<UnitRef, double> rosterPrices;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (scoringReference) typicalWorth_ = scoringReference->typicalUnitValue;
    else
#endif
    {
        ReferenceUnitScales(acting, typicalWorth_, goldPerValue);
        workerCost = CurrentWorkerCost();
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (labeled)
    {
        unitBase = request.markers->labelUnitBase;
        goldScale_ = *request.markers->labelGoldScale;
    }
    else if (scoringReference)
    {
        unitBase = RequestUnitBase(staged, player_, std::vector<UnitRef>(roster.begin(), roster.end()), scoringReference);
        goldScale_ = unitBase * scoringReference->goldPerValue;
    }
    else
#endif
    {
        unitBase = CurrentUnitBase(player_, roster, &rosterPrices);
        goldScale_ = unitBase * goldPerValue;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        // Opponents use current unit prices but the evaluated player's frozen gold terms.
        if (request.markers && request.markers->reference)
            goldScale_ = RequestGoldScale(staged, player_, std::vector<UnitRef>(roster.begin(), roster.end()),
                request.markers->reference);
#endif
    }
    const int actingPlunderModifier = acting.GetPlayerTraits()->GetPlunderModifier();
    // Scored decisions use the checkpoint values even after an ownership change. Live decisions
    // and opponents use the same population floor with the current game era.
    const int cityEra = std::max(1, static_cast<int>(GC.getGame().getCurrentEra()) + 1);
    const auto cityWorth = [&](CvCity& city)
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        if (scoringReference)
        {
            const auto found = scoringReference->cities.find(city.plot()->GetPlotIndex());
            if (found != scoringReference->cities.end()) return found->second.value;
        }
#endif
        return GradeCityValue(city.getEconomicValue(acting.GetID()), city.getPopulation(), cityEra);
    };
    double actingCityMean = 0.0;
    double cityUnits = 1.0;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (scoringReference)
    {
        actingCityMean = scoringReference->typicalCityValue;
        cityUnits = scoringReference->cityUnits;
    }
    else
#endif
    {
        int cityIndex = 0, count = 0;
        for (CvCity* city = acting.firstCity(&cityIndex); city; city = acting.nextCity(&cityIndex))
        {
            actingCityMean += cityWorth(*city);
            ++count;
        }
        if (count > 0) actingCityMean /= count;
        // Live requests have no campaign reference. Price the entire army at the request root.
        if (unitBase > 0.0 && typicalWorth_ > 0.0)
        {
            std::set<UnitRef> army;
            int index = 0;
            for (const CvUnit* unit = acting.firstUnit(&index); unit; unit = acting.nextUnit(&index))
                army.insert(UnitRef{ player_, unit->GetID() });
            cityUnits = TacticalCityUnits(CurrentUnitBase(player_, army), typicalWorth_, count);
        }
    }

    // Units by tile token, side, and native id: the actor's first, then the reward view's.
    typedef std::pair<std::pair<i32, i32>, std::pair<i32, UnitRef> > UnitKey;
    const auto sortedUnits = [&](const std::map<UnitRef, i32>& plots)
    {
        std::vector<UnitKey> keys;
        for (std::map<UnitRef, i32>::const_iterator unit = plots.begin(); unit != plots.end(); ++unit)
            keys.push_back(std::make_pair(std::make_pair(static_cast<i32>(map_.TileOf(unit->second)),
                static_cast<i32>(SideOf(unit->first.owner))), std::make_pair(unit->first.id, unit->first)));
        std::sort(keys.begin(), keys.end(), [](const UnitKey& left, const UnitKey& right)
        {
            if (left.first != right.first) return left.first < right.first;
            if (left.second.first != right.second.first) return left.second.first < right.second.first;
            return left.second.second < right.second.second;
        });
        return keys;
    };
    for (size_t pass = 0; pass < 2; ++pass)
    {
        const std::vector<UnitKey> unitOrder = sortedUnits(pass == 0 ? unitPlots : rewardUnitPlots);
        for (size_t index = 0; index < unitOrder.size(); ++index)
        {
            const UnitRef ref = unitOrder[index].second.second;
            const CvUnit* unit = ActorUnit(ref);
            UnitFacts facts;
            facts.ref = ref;
            facts.rootPlot = pass == 0 ? unitPlots[ref] : rewardUnitPlots[ref];
            facts.side = SideOf(ref.owner);
            facts.owned = ref.owner == player_;
            facts.remembered = pass == 0 && !facts.owned && unitRemembered[ref];
            facts.visible = !facts.remembered;
            facts.participant = pass == 0 &&
                std::find(request.participants.begin(), request.participants.end(), ref) != request.participants.end();
            facts.rootStats = facts.participant && root.GetUnitStats(ref.id) != 0;
            facts.startTile = facts.participant ? map_.TileOf(facts.rootPlot) : -1;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
            facts.roster = facts.owned && rosterLineages.count(UnitLineageKey(*unit->BoundRecord())) != 0;
#else
            facts.roster = facts.owned && roster.count(ref) != 0;
#endif
            facts.army = facts.owned && unit->getArmyID() != -1;
            facts.trade = false;
            // Both views price founders with our rules, just as the grade does.
            double worth;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
            if (scoringReference) worth = UnitFullWorth(staged, *unit->BoundRecord(), *scoringReference);
            else
#endif
            {
                const auto cached = rosterPrices.find(ref);
                worth = cached != rosterPrices.end() ? cached->second :
                    CurrentUnitWorth(*unit, player_, typicalWorth_, workerCost);
            }
            facts.valueKnown = typicalWorth_ > 0.0;
            facts.value = facts.valueKnown ? static_cast<f32>(worth / typicalWorth_) : 0.0f;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
            if (labeled)
                facts.protectedCivilian = facts.owned &&
                    request.markers->civilianLineages.count(UnitLineageKey(*unit->BoundRecord())) != 0;
            else
#endif
                facts.protectedCivilian = facts.owned && worth > 0.0 && region.count(facts.rootPlot) &&
                    IsPricedCivilian(unit->getUnitInfo());
            map_.unitByRef[ref] = static_cast<i16>(units_.size());
            map_.units.push_back(ref);
            units_.push_back(facts);
        }
        if (pass == 0) decision_.actor_units = static_cast<u16>(units_.size());
    }
    for (size_t index = 0; index < participants.size(); ++index)
        map_.participants.push_back(map_.UnitOf(request.participants[index]));

    // The shown routes in caravan token order. A step has a row when its plot is a revealed crop tile. Units no plan
    // moves are found on every step plot once: our own without a token, and foreign ones the acting team sees.
    const i16 actorUnitCount = static_cast<i16>(decision_.actor_units);
    for (const PendingRoute& pending : pendingRoutes)
    {
        RouteFacts route;
        route.trader = map_.UnitOf(pending.caravan);
        route.connection = pending.connection;
        route.own = pending.own;
        route.team = pending.team;
        route.domain = pending.domain;
        route.cutPlots = pending.cutPlots;
        route.plots = pending.plots;
        for (const i32 plot : pending.plots)
        {
            const i16 tile = map_.TileOf(plot);
            route.tiles.push_back(tile >= 0 && tiles_[tile].crop && tiles_[tile].revealed ? tile : static_cast<i16>(-1));
            if (stepOccupants_.count(plot) != 0) continue;
            std::vector<const CvUnit*>& occupants = stepOccupants_[plot];
            const CvPlot* facade = GC.getMap().plotByIndex(plot);
            for (int index = 0; facade != 0 && index < facade->getNumUnits(); ++index)
            {
                const CvUnit* unit = facade->getUnitByIndex(index);
                if (unit == 0 || unit->isDelayedDeath()) continue;
                const i16 token = map_.UnitOf(UnitRef{ static_cast<i8>(unit->getOwner()), unit->GetID() });
                if ((token >= 0 && token < actorUnitCount) ||
                    (unit->getOwner() != player_ && !VisibleUnit(*unit, team))) continue;
                occupants.push_back(unit);
            }
        }
        units_[route.trader].trade = true;
        routes_.push_back(route);
    }
    std::sort(routes_.begin(), routes_.end(),
        [](const RouteFacts& left, const RouteFacts& right) { return left.trader < right.trader; });

    // Cities by tile token: the actor's first, then the reward view's.
    for (size_t pass = 0; pass < 2; ++pass)
    {
        const std::map<CityRef, i32>& plots = pass == 0 ? cityPlots : rewardCityPlots;
        std::vector<std::pair<i32, CityRef> > cityOrder;
        for (std::map<CityRef, i32>::const_iterator city = plots.begin(); city != plots.end(); ++city)
            cityOrder.push_back(std::make_pair(static_cast<i32>(map_.TileOf(city->second)), city->first));
        std::sort(cityOrder.begin(), cityOrder.end(),
            [](const std::pair<i32, CityRef>& left, const std::pair<i32, CityRef>& right)
            {
                if (left.first != right.first) return left.first < right.first;
                return left.second < right.second;
            });
        for (size_t index = 0; index < cityOrder.size(); ++index)
        {
            const CityRef ref = cityOrder[index].second;
            CvCity* city = ActorCity(ref);
            CityFacts facts;
            facts.ref = ref;
            facts.plot = city->plot()->GetPlotIndex();
            facts.side = SideOf(ref.owner);
            facts.owned = ref.owner == player_;
            facts.remembered = pass == 0 && !facts.owned && cityRemembered[ref];
            facts.visible = !facts.remembered;
            facts.statsKnown = facts.owned || facts.visible || sourceSeen.count(std::make_pair(static_cast<u8>(ENTITY_CITY),
                std::make_pair(static_cast<i32>(ref.owner), ref.id))) != 0;
            facts.truthValueKnown = actingCityMean > 0.0;
            facts.truthValue = facts.truthValueKnown ? static_cast<f32>(cityWorth(*city) / actingCityMean) : 0.0f;
            facts.valueKnown = (facts.owned || facts.visible) && facts.truthValueKnown;
            facts.value = facts.valueKnown ? facts.truthValue : 0.0f;
            // Only a major civilization receives capture gold, and only a city at war can be taken.
            facts.captureGold = !facts.owned && acting.isMajorCiv() &&
                GET_TEAM(team).isAtWar(GET_PLAYER(static_cast<PlayerTypes>(ref.owner)).getTeam())
                ? ExpectedCaptureGold({ city->getPopulation(), city->getGameTurnAcquired(),
                    CaptureModifier(staged, ref, *city) }, actingPlunderModifier) : 0.0;
            map_.cityByRef[ref] = static_cast<i16>(cities_.size());
            map_.cities.push_back(ref);
            cities_.push_back(facts);
        }
        if (pass == 0) decision_.actor_cities = static_cast<u16>(cities_.size());
    }

    // Danger sources in token order: units, then cities.
    for (size_t index = 0; index < sourceOrder.size(); ++index)
    {
        DangerSourceToken source;
        source.kind = sourceOrder[index].first;
        if (source.kind == ENTITY_UNIT)
        {
            const UnitRef ref = { static_cast<i8>(sourceOrder[index].second.first), sourceOrder[index].second.second };
            source.token = map_.UnitOf(ref);
            source.remembered = units_[source.token].remembered;
        }
        else
        {
            const CityRef ref = { static_cast<i8>(sourceOrder[index].second.first), sourceOrder[index].second.second };
            source.token = map_.CityOf(ref);
            source.remembered = cities_[source.token].remembered;
        }
        map_.dangerSources.push_back(source);
    }
    std::sort(map_.dangerSources.begin(), map_.dangerSources.end(),
        [](const DangerSourceToken& left, const DangerSourceToken& right)
        {
            return left.kind != right.kind ? left.kind < right.kind : left.token < right.token;
        });

    // The request row, with the actor's token prefixes.
    const u16 actorUnits = decision_.actor_units;
    const u16 actorCities = decision_.actor_cities;
    std::memset(&decision_, 0, sizeof(decision_));
    decision_.actor_sides = static_cast<u8>(actorSides);
    decision_.actor_tiles = static_cast<u16>(tileOrder.size());
    decision_.actor_units = actorUnits;
    decision_.actor_cities = actorCities;
    decision_.move_denominator = static_cast<u16>(denominator);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    decision_.reward_view = request.markers != 0 && request.markers->rewardView ? 1 : 0;
#else
    decision_.reward_view = 0;
#endif
    decision_.flavor_risk = request.flavors[0];
    decision_.flavor_occupation = request.flavors[1];
    decision_.flavor_attrition = request.flavors[2];
    decision_.flavor_hold_city = request.flavors[3];
    decision_.flavor_hold_ground = request.flavors[4];
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    decision_.flavor_gold = ResolveGoldFlavor(request.markers != 0 ? request.markers->goldOverride : std::nullopt,
        scoringReference, staged.World(), player_);
#else
    const int gold = GC.getInfoTypeForString("FLAVOR_GOLD");
    decision_.flavor_gold = gold < 0 ? kMilitaryFlavorNeutral :
        GradeFlavorFromPersonality(acting.GetGrandStrategyAI()->GetPersonalityAndGrandStrategy(static_cast<FlavorTypes>(gold)));
#endif
    decision_.target_tile = targetKnown ? map_.TileOf(target->GetPlotIndex()) : -1;
    decision_.march = request.march;
    decision_.return_to_start = request.returnToStart ? 1 : 0;
    decision_.parent_kind = static_cast<u8>(request.kind);
    decision_.action_families = static_cast<u8>(request.actionFamilies & POLICY_ACTION_ALL);
    // The ground base B the request's label divides by: the label's own, or the roster plus the root weight of our
    // plots in the area.
    double land = 0.0;
    for (size_t token = 0; !labeled && token < tiles_.size(); ++token)
    {
        if (!tiles_[token].region || GC.getMap().plotByIndex(tiles_[token].plot)->getOwner() != player_) continue;
        double weight = 0.0;
        double stake = 0.0;
        RootGround(tiles_[token], false, &weight, &stake);
        land += weight;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (labeled) decision_.ground_base = static_cast<f32>(request.markers->labelGroundBase);
    else
#endif
        decision_.ground_base = static_cast<f32>(GradeGroundBase(static_cast<u32>(rosterLineages.size()), land));
    // The army total the label's unit losses divide by, in typical units like every unit value.
    if (typicalWorth_ > 0.0) decision_.unit_base = static_cast<f32>(unitBase / typicalWorth_);
    decision_.city_units = decision_.unit_base > 0.0f ? static_cast<f32>(cityUnits) : 1.0f;
    // Root knowledge fixes these rates for the plan, including when a later node kills the unit.
    // Emit by unit token and combat class code. The codes must fit the contract's fixed range.
    if (GC.getNumUnitCombatClassInfos() + 2 > kCombatClassCodes)
        throw std::runtime_error("local tokens: the loaded rules have " + std::to_string(GC.getNumUnitCombatClassInfos()) +
            " combat classes, more than the " + std::to_string(kCombatClassCodes - 2) + " the contract's combatClassCodes holds");
    for (size_t token = 0; token < decision_.actor_units; ++token)
    {
        const UnitFacts& facts = units_[token];
        if (!facts.owned && !facts.visible) continue;
        const CvUnit& unit = *ActorUnit(facts.ref);
        for (int combat = 0; combat < GC.getNumUnitCombatClassInfos(); ++combat)
        {
            const UnitCombatTypes type = static_cast<UnitCombatTypes>(combat);
            AdjacencyModifierRow row = { static_cast<i16>(token), CategoryCode(type),
                ClampI8(unit.getCombatModPerAdjacentUnitCombatModifier(type)),
                ClampI8(unit.getCombatModPerAdjacentUnitCombatAttackMod(type)),
                ClampI8(unit.getCombatModPerAdjacentUnitCombatDefenseMod(type)) };
            if (row.generic != 0 || row.attack != 0 || row.defense != 0) adjacencyModifiers_.push_back(row);
        }
    }
    StartNode(root);
    for (size_t token = 0; token < units_.size(); ++token)
    {
        const CvUnit& unit = *ActorUnit(units_[token].ref);
        units_[token].rootHp = unit.GetCurrHitPoints() - ConditionAt(root, unit).damage;
    }
    return true;
}

// Returns the tile token of a plot among the actor's tiles, or -1.
i16 LocalTokenAdapter::ActorTileOf(i32 plotIndex) const
{
    const i16 tile = map_.TileOf(plotIndex);
    return tile < static_cast<i16>(decision_.actor_tiles) ? tile : -1;
}

// Returns the side token of a player, or -1.
i8 LocalTokenAdapter::SideOf(i8 player) const
{
    for (size_t index = 0; index < map_.sidePlayers.size(); ++index)
        if (map_.sidePlayers[index] == player) return static_cast<i8>(index);
    return -1;
}

// Builds one tile row at a node. A plot unrevealed at the root counts as revealed and visible once the
// node holds a tactical plot for it that the root did not, which is how a planned move's
// doVisibilityUpdate reveals terrain. Unrevealed plots keep only their coordinates. The truth row sees
// every plot as visible. ground_weight and ground_stake read the root alone (RootGround), so they stay the same at
// every node of the plan.
// pillage_loss is the owner-side pillage gold of our visible, unpillaged improvement, as a share of the gold scale.
TileRow LocalTokenAdapter::EncodeTile(size_t token, const CvTacticalPosition& node, bool truth) const
{
    const TileFacts& facts = tiles_[token];
    TileRow row;
    std::memset(&row, 0, sizeof(row));
    row.ground_weight = 1.0f;
    row.q = facts.q;
    row.r = facts.r;
    row.core = facts.core ? 1 : 0;
    const bool plannedReveal = !truth && !facts.revealed && !facts.rootTactical && node.getTactPlot(facts.plot) != 0;
    const bool revealed = truth || facts.revealed || plannedReveal;
    const bool visible = truth || facts.visible || plannedReveal;
    u16 flags = facts.crop ? TILE_CROP : 0;
    if (facts.placed) flags |= TILE_PLACED;
    if (facts.region) flags |= TILE_REGION;
    if (!revealed)
    {
        for (size_t i = 0; i < decision_.actor_cities && i < cities_.size(); ++i)
            if (cities_[i].plot == facts.plot) row.our_defense = row.enemy_defense = 100;
        row.flags = flags;
        return row;
    }
    flags |= TILE_REVEALED;
    if (visible) flags |= TILE_VISIBLE;
    const CvPlot& plot = *GC.getMap().plotByIndex(facts.plot);
    const TeamTypes team = static_cast<TeamTypes>(team_);
    u8 topology = 0;
    if (plot.isHills()) topology |= TOPOLOGY_HILLS;
    if (plot.isMountain()) topology |= TOPOLOGY_MOUNTAIN;
    if (plot.isWater()) topology |= TOPOLOGY_WATER;
    if (plot.isDeepWater()) topology |= TOPOLOGY_DEEP_WATER;
    if (plot.isLake()) topology |= TOPOLOGY_LAKE;
    if (plot.isCoastalLand()) topology |= TOPOLOGY_COASTAL_LAND;
    if (plot.isFreshWater()) topology |= TOPOLOGY_FRESH_WATER;
    if (plot.isImpassable(team)) topology |= TOPOLOGY_IMPASSABLE;
    row.topology = topology;
    for (int direction = 0; direction < NUM_DIRECTION_TYPES; ++direction)
        if (plot.isRiverCrossing(static_cast<DirectionTypes>(direction))) row.river_edges |= static_cast<u8>(1U << direction);
    // Improvement and route are current when visible and remembered when only revealed; a planned
    // pillage at this node pillages the improvement, or the route when there is none.
    const int improvement = visible ? plot.getImprovementType() : plot.getRevealedImprovementType(team);
    bool improvementPillaged = visible && improvement != NO_IMPROVEMENT && plot.IsImprovementPillaged();
    bool route = (visible ? plot.getRouteType() : plot.getRevealedRouteType(team)) != NO_ROUTE;
    if (node.plotHasAssignmentOfType(facts.plot, A_PILLAGE))
    {
        if (improvement != NO_IMPROVEMENT && !improvementPillaged) improvementPillaged = true;
        else route = false;
    }
    if (improvement != NO_IMPROVEMENT) flags |= TILE_IMPROVEMENT;
    if (improvementPillaged) flags |= TILE_PILLAGED;
    if (route) flags |= TILE_ROUTE;
    // A strategic or luxury resource the acting team has revealed, the plots ground weights higher.
    const bool resource = IsGroundResource(*context_, plot, team);
    if (resource) flags |= TILE_RESOURCE;
    double weight = 0.0;
    double stake = 0.0;
    RootGround(facts, truth, &weight, &stake);
    row.ground_weight = static_cast<f32>(weight);
    row.ground_stake = static_cast<f32>(stake);
    // The gold the grade charges if another team pillages our visible, unpillaged improvement here.
    if (visible && improvement != NO_IMPROVEMENT && !improvementPillaged && plot.getOwner() == player_ &&
        goldScale_ > 0.0)
    {
        const CvImprovementEntry* entry = GC.getImprovementInfo(static_cast<ImprovementTypes>(improvement));
        if (entry != 0)
            row.pillage_loss = static_cast<f32>(PillageLossGold(static_cast<PlayerTypes>(player_), *entry) / goldScale_);
    }
    int moveCost = 0;
    if (plot.getFeatureType() != NO_FEATURE)
    {
        CvFeatureInfo* feature = GC.getFeatureInfo(plot.getFeatureType());
        moveCost = feature != 0 ? feature->getMovementCost() : 0;
    }
    else
    {
        CvTerrainInfo* terrain = GC.getTerrainInfo(plot.getTerrainType());
        moveCost = terrain != 0 ? terrain->getMovementCost() : 0;
    }
    if (plot.isHills() || plot.isMountain()) moveCost += GD_INT_GET(HILLS_EXTRA_MOVEMENT);
    row.move_cost = ClampUnsigned<u8>(moveCost, 255);
    if (visible) row.owner_rel = RelationOf(player_, plot.getOwner(), friends_, presumed_);
    else
    {
        const int remembered = plot.getRevealedOwner(team, false);
        row.owner_rel = remembered == NO_PLAYER ? REL_UNKNOWN : RelationOf(player_, remembered, friends_, presumed_);
    }
    // A city plot counts 100 for either side. Elsewhere an unpillaged improvement adds its defense for the side that
    // can use it: ours, teammate or a known empty plot for us, a war enemy or a known empty plot for the enemy.
    const bool unowned = row.owner_rel == REL_NONE;
    const bool ours = unowned || row.owner_rel == REL_SELF || row.owner_rel == REL_TEAMMATE;
    const bool enemys = unowned || row.owner_rel == REL_WAR_MAJOR || row.owner_rel == REL_WAR_MINOR ||
        row.owner_rel == REL_BARBARIAN;
    const int bare = PlotDefense(plot, NO_IMPROVEMENT, false, plot.isCity());
    const int improved = PlotDefense(plot, improvement, improvementPillaged, plot.isCity());
    row.our_defense = ClampUnsigned<u8>(ours ? improved : bare, 255);
    row.enemy_defense = ClampUnsigned<u8>(enemys ? improved : bare, 255);
    const CvDangerPlotContents* contents = ActorDanger(*context_, static_cast<PlayerTypes>(player_), facts.plot);
    row.fixed_damage = contents != 0 ? ClampI16(const_cast<CvDangerPlotContents*>(contents)->GetDanger(true)) : 0;
    row.flags = flags;
    return row;
}

// Weighs the plot as the grade does (GroundWeight), with the improvement and owner the root shows: current where the
// root sees the plot, remembered elsewhere, and no planned reveal or pillage. A labeled request reads the stake its
// label froze at admission, 0 off the label's area, so every root of the label shares it. Otherwise the stake is the
// value file's GroundStake for that owner inside the request's area, where a player at war with ours or the
// barbarians is hostile, and 0 outside it. A plot the root has not revealed weighs 1 with no stake.
void LocalTokenAdapter::RootGround(const TileFacts& facts, bool truth, double* weight, double* stake) const
{
    *weight = 1.0;
    *stake = 0.0;
    if (!truth && !facts.revealed) return;
    const CvPlot& plot = *GC.getMap().plotByIndex(facts.plot);
    const TeamTypes team = static_cast<TeamTypes>(team_);
    const bool visible = truth || facts.visible;
    const int improvement = visible ? plot.getImprovementType() : plot.getRevealedImprovementType(team);
    const bool pillaged = visible && improvement != NO_IMPROVEMENT && plot.IsImprovementPillaged();
    *weight = GroundWeight(plot, improvement, pillaged, plot.isCity(), IsGroundResource(*context_, plot, team),
        IsGroundBonus(*context_, plot, team));
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (labeledGround_)
    {
        const std::map<i32, double>::const_iterator frozen = labelGroundStakes_.find(facts.plot);
        if (frozen != labelGroundStakes_.end()) *stake = frozen->second;
        return;
    }
#endif
    if (!facts.region) return;
    const int owner = visible ? plot.getOwner() : plot.getRevealedOwner(team, false);
    const u8 rel = RelationOf(player_, owner, friends_, presumed_);
    *stake = GroundStake(owner == player_, rel == REL_WAR_MAJOR || rel == REL_WAR_MINOR || rel == REL_BARBARIAN,
        plot.isCity(), *weight);
}

// Builds one unit row at a node. Hit points and position come from the unit's condition there, and a participant's
// moves and attacks from the node's stats. The truth row sees every unit with its stats and value.
bool LocalTokenAdapter::EncodeUnit(size_t token, const CvTacticalPosition& node, bool truth, UnitRow* row,
    std::string* reason, bool project) const
{
    const UnitFacts& facts = units_[token];
    const CvUnit& unit = *ActorUnit(facts.ref);
    const bool visible = truth || facts.visible;
    const bool remembered = !truth && facts.remembered;
    std::memset(row, 0, sizeof(*row));
    const UnitCondition& now = ConditionAt(node, unit);
    const i32 plot = now.plot;
    u32 flags = now.killed ? UNIT_KILLED : 0;
    int moves = unit.getMoves();
    int attacks = unit.getNumAttacks() - unit.getNumAttacksMadeThisTurn();
    bool moved = false;
    if (facts.participant) flags |= UNIT_PARTICIPANT;
    if (facts.roster) flags |= UNIT_ROSTER;
    if (facts.protectedCivilian) flags |= UNIT_PROTECTED_CIVILIAN;
    if (facts.trade) flags |= UNIT_TRADE;
    if (facts.army) flags |= UNIT_ARMY;
    if (facts.rootStats)
    {
        const SUnitStats* stats = node.GetUnitStats(facts.ref.id);
        if (stats != 0)
        {
            moves = stats->iMovesLeft;
            attacks = stats->iAttacksLeft;
            moved = plot != facts.rootPlot || stats->iMovesLeft != unit.getMoves();
            if (node.getAvailableUnitStats(facts.ref.id) == 0) flags |= UNIT_FINISHED;
        }
    }
    else if (facts.participant)
        flags |= UNIT_FINISHED;
    row->tile = map_.TileOf(plot);
    if (row->tile < 0)
    {
        if (reason != 0) *reason = "local-tokens-unit-outside-tiles";
        return false;
    }
    row->hp = ClampUnsigned<u16>(std::min(unit.GetMaxHitPoints(), unit.GetCurrHitPoints() - now.damage), 65535);
    // The full movement allowance is public for every unit.
    row->max_moves = ClampUnsigned<u16>(unit.maxMoves(), 65535);
    if (facts.owned)
    {
        flags |= UNIT_BUDGETS_KNOWN;
        row->moves = ClampUnsigned<u16>(moves, 65535);
        row->attacks = ClampUnsigned<u8>(attacks, 255);
    }
    if (project)
    {
        row->flags = flags;
        return true;
    }
    row->start_tile = facts.startTile;
    row->side = facts.side;
    row->combat_class = CategoryCode(unit.getUnitCombatType());
    row->domain = CategoryCode(unit.getDomainType());
    row->root_hp = ClampUnsigned<u16>(std::min(unit.GetMaxHitPoints(), facts.rootHp), 65535);
    row->max_hp = ClampUnsigned<u16>(unit.GetMaxHitPoints(), 65535);
    if (facts.owned || visible) flags |= UNIT_VISIBLE;
    if (remembered) flags |= UNIT_REMEMBERED;
    // Strength, range and attacks follow the same boundary as level and abilities: native danger reads the real unit,
    // so remembered units show them too.
    row->range = ClampUnsigned<u8>(unit.GetRange(), 255);
    row->combat = ClampUnsigned<u8>(unit.GetBaseCombatStrength(), 255);
    row->ranged_combat = ClampUnsigned<u8>(unit.GetBaseRangedCombatStrength(), 255);
    row->max_attacks = ClampUnsigned<u8>(unit.getNumAttacks(), 255);
    if (facts.owned || visible)
    {
        const CvPlot& at = *GC.getMap().plotByIndex(plot);
        flags |= UNIT_STATS_KNOWN;
        row->sight_range = ClampUnsigned<u8>(unit.visibilityRange(false), 255);
        row->sight_range_embarked = ClampUnsigned<u8>(unit.visibilityRange(true), 255);
        // The movement a pillage costs, as CvUnit::pillage charges it.
        const int denominator = decision_.move_denominator;
        row->pillage_cost = ClampUnsigned<u8>(unit.hasFreePillageMove() ? 0
            : unit.HasHalfPillageMove() ? denominator / 2 : denominator, 255);
        row->same_tile_heal = ClampI8(unit.getSameTileHeal());
        row->adjacent_tile_heal = ClampI8(unit.getAdjacentTileHeal());
        row->heal_on_kill = ClampI8(unit.getHPHealedIfDefeatEnemy());
        // Native flanking multiplies this rate by the difference in flanker power.
        row->flank_modifier = ClampI8(unit.GetFlankAttackModifier() + GD_INT_GET(BONUS_PER_ADJACENT_FRIEND));
        row->flank_power = ClampUnsigned<u8>(unit.GetFlankPower(), 255);
        // Strength modifiers with or without adjacent friendly units.
        row->adjacent_modifier = ClampI8(unit.GetAdjacentModifier());
        row->no_adjacent_modifier = ClampI8(unit.GetNoAdjacentUnitModifier());
        // Give auras follow ResolveGiveAuras, using this node's movement budget.
        if (MOD_API_AREA_EFFECT_PROMOTIONS && unit.getGiveDomain() != NO_DOMAIN &&
            (!unit.isGiveOnlyOnStartingTurn() || moves >= unit.maxMoves()) &&
            (unit.getGiveCombatMod() != 0 || unit.getGiveDefenseMod() != 0 || unit.getGiveOutsideFriendlyLandsModifier() != 0))
        {
            row->give_combat = ClampI8(unit.getGiveCombatMod());
            row->give_defense = ClampI8(unit.getGiveDefenseMod());
            row->give_outside_lands = ClampI8(unit.getGiveOutsideFriendlyLandsModifier());
            row->aura_range = ClampUnsigned<u8>(unit.GetNearbyUnitPromotionsRange(), 255);
            row->aura_domain = CategoryCode(unit.getGiveDomain());
        }
        // ResolveReverseGeneral excludes land providers embarked at the row's plot.
        if (unit.getNearbyEnemyCombatMod() != 0 && !(unit.getDomainType() == DOMAIN_LAND && EmbarkedAt(unit, at)))
        {
            row->reverse_general = ClampI8(unit.getNearbyEnemyCombatMod());
            row->reverse_general_range = ClampUnsigned<u8>(unit.getNearbyEnemyCombatRange(), 255);
        }
        if (EmbarkedAt(unit, at)) flags |= UNIT_EMBARKED;
        if (at.isCity() && at.getOwner() == unit.getOwner()) flags |= UNIT_GARRISONED;
        if (unit.isSetUpForRangedAttack() && !moved) flags |= UNIT_SET_UP_RANGED;
        if (unit.IsFortified() && !moved) flags |= UNIT_FORTIFIED;
    }
    row->flags = flags;
    flags |= EncodeAntiAir(node, facts, facts.owned || visible, row);
    if (facts.valueKnown)
    {
        flags |= UNIT_VALUE_KNOWN;
        row->value = facts.value;
    }
    // Level and abilities follow the boundary of a remembered unit's hit points and position: native
    // danger reads the real unit, so every token shows them.
    flags |= UNIT_LEVEL_KNOWN;
    row->level = ClampUnsigned<u8>(unit.getLevel(), 255);
    row->abilities = AbilityBits(unit);
    // VP allows one withdrawal a turn, spent live or by an escape the plan has taken.
    const bool spent = unit.getHasWithdrawnThisTurn() || (MOD_BALANCE_VP && now.escaped);
    row->withdraw_prob = spent ? 0 : ClampUnsigned<u8>(unit.getExtraWithdrawal(), 100);
    row->unit_capture = CaptureChance(unit);
    // With the air search, an aircraft shows its carrier's token, and a participating one the
    // distance from its base to the target, its group's size, whether it leads the group, and
    // whether its base lies outside the search area.
    row->carrier = -1;
    if (MOD_VOX_TACTICAL_AIR_SEARCH && unit.getDomainType() == DOMAIN_AIR)
    {
        const CvUnit* transport = unit.getTransportUnit();
        if (transport != 0) row->carrier = map_.UnitOf(UnitRef{ static_cast<i8>(transport->getOwner()), transport->GetID() });
        const SUnitStats* stats = facts.participant ? node.getAvailableUnitStats(facts.ref.id) : 0;
        if (stats != 0 && stats->eMoveStrategy == MS_AIR)
        {
            if (node.isAirGroupLeader(stats->iUnitID)) flags |= UNIT_AIR_LEADER;
            int size = 1;
            if (stats->iAirGroup >= 0)
            {
                size = 0;
                const std::vector<SUnitStats>& available = node.getAvailableUnits();
                for (size_t index = 0; index < available.size(); ++index)
                    if (available[index].iAirGroup == stats->iAirGroup) ++size;
            }
            row->group_size = ClampUnsigned<u8>(size, 255);
            if (gTargetPlot != 0)
                row->base_distance = ClampUnsigned<u8>(TacticalAIHelpers::GetPlotDistanceToTarget(plot, DOMAIN_AIR), 255);
            if (!InSearchArea(plot, DOMAIN_AIR)) flags |= UNIT_BASE_OFF_BOARD;
        }
    }
    row->flags = flags;
    const std::map<i16, f32>::const_iterator gold = planGold_.find(static_cast<i16>(token));
    row->plan_gold = gold != planGold_.end() ? gold->second : 0.0f;
    const std::map<i16, f32>::const_iterator intercept = interceptGold_.find(static_cast<i16>(token));
    row->intercept_gold = intercept != interceptGold_.end() ? intercept->second : 0.0f;
    return true;
}

// Fills one unit row's anti-air columns. Abilities follow the level's boundary, so remembered units show them too.
// Duty follows native canIntercept with the plan's plot and hit points: alive, not embarked, and for an aircraft already
// patrolling or given a patrol by the plan. A strike or sweep of our own aircraft ends its patrol, and a sweep that meets
// no interceptor spends only a move.
u32 LocalTokenAdapter::EncodeAntiAir(const CvTacticalPosition& node, const UnitFacts& facts, bool visible,
    UnitRow* row) const
{
    const CvUnit& unit = *ActorUnit(facts.ref);
    const bool air = unit.getDomainType() == DOMAIN_AIR;
    // Without the air rules option every unit answers a strike with the same native base value.
    row->base_air_defense_damage = ClampUnsigned<u8>(MOD_BALANCE_AIR_UNIT_CHANGES
        ? unit.getUnitInfo().GetBaseLandAirDefense() + unit.getLandAirDefenseValue() : 10, 255);
    if (air)
    {
        row->intercept_evasion_chance = ClampUnsigned<u8>(unit.evasionProbability(), 100);
        row->anti_air_damage_taken_modifier = ClampI16(unit.GetInterceptionDefenseDamageModifier());
    }
    if (!HasInterception(unit)) return 0;
    row->intercept_chance = static_cast<u8>(InterceptionChance(unit, row->hp));
    row->intercept_range = ClampUnsigned<u8>(unit.GetAirInterceptRange(), 255);
    row->interceptions_per_turn = ClampUnsigned<u8>(unit.GetNumInterceptions(), 255);
    row->intercept_strength_bonus = ClampI16(unit.GetInterceptionCombatModifier() + unit.domainModifier(DOMAIN_AIR));
    if (!visible || row->hp == 0) return 0;
    const std::map<UnitRef, InterceptionTally>::const_iterator tally = interceptions_.find(facts.ref);
    row->interceptions_left = ClampUnsigned<u8>(
        InterceptionsLeft(unit, tally != interceptions_.end() ? tally->second.used : 0), 255);
    if ((row->flags & UNIT_EMBARKED) != 0) return 0;
    if (!air) return UNIT_INTERCEPT_ON_DUTY;
    if (facts.rootStats)
    {
        const std::vector<STacticalAssignment>& history = node.getAssignments();
        for (size_t index = 0; index < history.size(); ++index)
            if (history[index].eAssignmentType == A_AIRPATROL && history[index].iUnitID == facts.ref.id)
                return UNIT_INTERCEPT_ON_DUTY;
    }
    if (unit.GetActivityType() != ACTIVITY_INTERCEPT) return 0;
    if (facts.rootStats)
    {
        const SUnitStats* before = root_->GetUnitStats(facts.ref.id);
        const SUnitStats* now = node.GetUnitStats(facts.ref.id);
        if (now->iAttacksLeft != before->iAttacksLeft || now->iMovesLeft != before->iMovesLeft) return 0;
    }
    return UNIT_INTERCEPT_ON_DUTY;
}

// Builds one city row at a node: native hit points less the node's damage, and the acting side once a
// planned melee kill captures it. The truth row sees every city with its stats and value.
CityRow LocalTokenAdapter::EncodeCity(size_t token, const CvTacticalPosition& node, bool truth) const
{
    const CityFacts& facts = cities_[token];
    CityRow row;
    std::memset(&row, 0, sizeof(row));
    row.tile = map_.TileOf(facts.plot);
    row.side = capturedCities_.count(facts.plot) != 0 ? 0 : facts.side;
    row.root_side = facts.side;
    u8 flags = 0;
    if (facts.owned || truth || facts.visible) flags |= CITY_VISIBLE;
    if (!truth && facts.remembered) flags |= CITY_REMEMBERED;
    if (truth || facts.statsKnown)
    {
        const CvCity* city = ActorCity(facts.ref);
        flags |= CITY_STATS_KNOWN;
        row.hp = ClampUnsigned<u16>(static_cast<long long>(city->GetMaxHitPoints()) - city->getDamage() -
            (facts.owned ? 0 : CityDamageAt(node, facts.ref.id, facts.plot)), 65535);
        row.root_hp = ClampUnsigned<u16>(static_cast<long long>(city->GetMaxHitPoints()) - city->getDamage() -
            (facts.owned ? 0 : CityDamageAt(*root_, facts.ref.id, facts.plot)), 65535);
        row.max_hp = city->GetMaxHitPoints();
        row.strength = city->getStrengthValue();
        row.ranged_strength = city->getStrengthValueRanged();
        bool indirect = false;
        row.range = ClampUnsigned<u8>(city->getBombardRange(indirect), 255);
    }
    if (truth ? facts.truthValueKnown : facts.valueKnown)
    {
        flags |= CITY_VALUE_KNOWN;
        row.value = truth ? facts.truthValue : facts.value;
    }
    // A remembered city's population is unknown, and a city the plan has taken pays nothing more.
    if ((truth || facts.visible) && goldScale_ > 0.0 && capturedCities_.count(facts.plot) == 0)
        row.capture_gold = static_cast<f32>(facts.captureGold / goldScale_);
    row.flags = flags;
    return row;
}

// Appends one participant's reach rows at a node: the cached paths usable in this position plus
// its current plot. A finished participant keeps only its current plot; a killed one has none.
// Rebuild the destination list at every node. Only individual rows are memoized.
bool LocalTokenAdapter::EncodeReach(size_t participant, const CvTacticalPosition& node, std::vector<ReachRow>* rows,
    std::string* reason) const
{
    const i16 token = map_.participants[participant];
    const UnitFacts& facts = units_[token];
    if (!facts.rootStats) return true;
    const SUnitStats* stats = node.GetUnitStats(facts.ref.id);
    const CvUnit& unit = *ActorUnit(facts.ref);
    if (stats == 0 || unit.GetCurrHitPoints() - stats->iSelfDamage <= 0) return true;
    const i32 current = ActorPlot(node, unit, *stats);
    std::map<i32, int> reached;
    reached[current] = stats->iMovesLeft;
    if (node.getAvailableUnitStats(facts.ref.id) != 0)
    {
        const ReachablePlots& reach = VoxLocalTokenAccess::Reach(node, *stats);
        for (ReachablePlots::const_iterator plot = reach.begin(); plot != reach.end(); ++plot)
            if (plot->iPlotIndex != current && node.getTactPlotForMove(plot->iPlotIndex, &unit))
                reached[plot->iPlotIndex] = plot->iMovesLeft;
    }
    const std::set<i32> spentPlots = SpentPlots(node);
    UnitRelocations relocations;
    node.getRelocatedUnits(relocations);
    for (std::map<i32, int>::const_iterator entry = reached.begin(); entry != reached.end(); ++entry)
    {
        const bool planned = node.plotHasAssignmentOfType(entry->first, A_PILLAGE);
        const bool spent = spentPlots.count(entry->first) != 0;
        const ReachKey key = {{ token, entry->first, entry->second, stats->iMaxMoves, (planned ? 1 : 0) | (spent ? 2 : 0) }};
        const CvPlot& plot = *GC.getMap().plotByIndex(entry->first);
        std::map<ReachKey, ReachRow>::const_iterator found = reachRows_.find(key);
        if (found == reachRows_.end())
        {
            ReachRow row;
            std::memset(&row, 0, sizeof(row));
            row.unit = token;
            row.tile = map_.TileOf(entry->first);
            if (row.tile < 0)
            {
                if (reason != 0) *reason = "local-tokens-reach-outside-tiles";
                return false;
            }
            row.moves_left = ClampUnsigned<u16>(entry->second, 65535);
            u8 flags = EmbarkedAt(unit, plot) ? REACH_EMBARKED : 0;
            // Pillage pays only for a visible improvement, which a planned pillage at this node has
            // already taken; a fogged improvement's state is unknown.
            const TileFacts& tile = tiles_[row.tile];
            if (tile.visible || planned) flags |= REACH_PILLAGE_KNOWN;
            const int improvement = plot.getImprovementType();
            CvImprovementEntry* entryInfo = improvement == NO_IMPROVEMENT ? 0
                : GC.getImprovementInfo(static_cast<ImprovementTypes>(improvement));
            if (tile.visible && !planned && entryInfo != 0 && !plot.IsImprovementPillaged() && unit.canPillage(&plot))
            {
                if (goldScale_ > 0.0) row.pillage_gold = static_cast<f32>(ExpectedPillageGold(unit, plot, *entryInfo) / goldScale_);
                row.pillage_heal = ClampUnsigned<u8>(unit.getPillageHealAmount(&plot, true), 255);
            }
            // Ending a move on a revealed barbarian camp pays once, so a plot whose reward the plan already
            // took pays nothing more.
            if (!spent && goldScale_ > 0.0) row.entry_gold = static_cast<f32>(ExpectedCampGold(unit, plot) / goldScale_);
            row.flags = flags;
            found = reachRows_.insert(std::make_pair(key, row)).first;
        }
        rows->push_back(found->second);
        // Medics heal from where this node has them, so the cached row holds no heal.
        rows->back().heal = ClampUnsigned<u8>(HealCredit(unit, plot, entry->second, stats->iMaxMoves, relocations), 255);
    }
    return true;
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#define VOX_LT_COPY(type, name) truthRow.name = row.name;

// Appends the truth rows of the actor's tokens whose reward view row differs from the base row. The
// reward view's own tokens already store the truth in their base rows.
bool LocalTokenAdapter::EncodeTruth(const CvTacticalPosition& node, TokenState* state, std::string* reason) const
{
    for (size_t token = 0; token < decision_.actor_tiles; ++token)
    {
        const TileRow row = EncodeTile(token, node, true);
        if (std::memcmp(&row, &state->tiles[token], sizeof(TileRow)) == 0) continue;
        TileTruthRow truthRow;
        truthRow.tile = static_cast<i16>(token);
        VOX_LT_TILE_MODEL_COLUMNS(VOX_LT_COPY)
        state->tileTruth.push_back(truthRow);
    }
    for (size_t token = 0; token < decision_.actor_units; ++token)
    {
        UnitRow row;
        if (!EncodeUnit(token, node, true, &row, reason)) return false;
        if (std::memcmp(&row, &state->units[token], sizeof(UnitRow)) == 0) continue;
        UnitTruthRow truthRow;
        truthRow.unit = static_cast<i16>(token);
        VOX_LT_UNIT_COLUMNS(VOX_LT_COPY)
        state->unitTruth.push_back(truthRow);
    }
    for (size_t token = 0; token < decision_.actor_cities; ++token)
    {
        const CityRow row = EncodeCity(token, node, true);
        if (std::memcmp(&row, &state->cities[token], sizeof(CityRow)) == 0) continue;
        CityTruthRow truthRow;
        truthRow.city = static_cast<i16>(token);
        VOX_LT_CITY_COLUMNS(VOX_LT_COPY)
        state->cityTruth.push_back(truthRow);
    }
    return true;
}

#undef VOX_LT_COPY

// Applies the current node's truth rows, keeping columns that truth does not carry.
void ApplyTruth(TokenState* state)
{
#define VOX_LT_READ_TRUTH(type, name) row.name = truth.name;
    for (const TileTruthRow& truth : state->tileTruth)
    {
        TileRow& row = state->tiles[truth.tile];
        VOX_LT_TILE_MODEL_COLUMNS(VOX_LT_READ_TRUTH)
    }
    for (const UnitTruthRow& truth : state->unitTruth)
    {
        UnitRow& row = state->units[truth.unit];
        VOX_LT_UNIT_COLUMNS(VOX_LT_READ_TRUTH)
    }
    for (const CityTruthRow& truth : state->cityTruth)
    {
        CityRow& row = state->cities[truth.city];
        VOX_LT_CITY_COLUMNS(VOX_LT_READ_TRUTH)
    }
#undef VOX_LT_READ_TRUTH
    state->tileTruth.clear();
    state->unitTruth.clear();
    state->cityTruth.clear();
}

// Reduces one state of a reward view root to the actor's view.
void ActorView(const DecisionRow& decision, TokenState* state)
{
    state->tileTruth.clear();
    state->unitTruth.clear();
    state->cityTruth.clear();
    if (decision.reward_view == 0) return;
    const i16 tiles = static_cast<i16>(decision.actor_tiles);
    const i16 units = static_cast<i16>(decision.actor_units);
    const i16 cities = static_cast<i16>(decision.actor_cities);
    state->tiles.resize(decision.actor_tiles);
    state->units.resize(decision.actor_units);
    state->cities.resize(decision.actor_cities);
    state->adjacencyModifiers.erase(std::remove_if(state->adjacencyModifiers.begin(), state->adjacencyModifiers.end(),
        [&](const AdjacencyModifierRow& row) { return row.unit >= units; }), state->adjacencyModifiers.end());
    for (size_t index = 0; index < state->units.size(); ++index)
        if (state->units[index].carrier >= units) state->units[index].carrier = -1;
    // Answers whether a token reference lies inside a prefix; -1 names no token and stays.
    const auto inside = [](i16 token, i16 count) { return token < count; };
    const auto entity = [&](u8 kind, i16 token) { return inside(token, kind == ENTITY_UNIT ? units : cities); };
    state->reach.erase(std::remove_if(state->reach.begin(), state->reach.end(), [&](const ReachRow& row)
    {
        return !inside(row.unit, units) || !inside(row.tile, tiles);
    }), state->reach.end());
    state->attackOptions.erase(std::remove_if(state->attackOptions.begin(), state->attackOptions.end(),
        [&](const AttackOptionRow& row)
        {
            return !inside(row.unit, units) || !inside(row.origin, tiles) || !inside(row.target, tiles);
        }), state->attackOptions.end());
    state->exposure.erase(std::remove_if(state->exposure.begin(), state->exposure.end(), [&](const ExposureRow& row)
    {
        return !entity(row.entity_kind, row.entity) || !inside(row.tile, tiles) || !entity(row.source_kind, row.source);
    }), state->exposure.end());
    state->optionVictims.erase(std::remove_if(state->optionVictims.begin(), state->optionVictims.end(),
        [&](const OptionVictimRow& row)
        {
            return !inside(row.unit, units) || !inside(row.target, tiles) || !inside(row.victim, units);
        }), state->optionVictims.end());
    state->tradeSteps.erase(std::remove_if(state->tradeSteps.begin(), state->tradeSteps.end(),
        [&](const TradeStepRow& row) { return !inside(row.trader, units) || !inside(row.tile, tiles); }),
        state->tradeSteps.end());
    state->legal.erase(std::remove_if(state->legal.begin(), state->legal.end(), [&](const LegalRow& row)
    {
        return !inside(row.actor, units) || !inside(row.tile, tiles) || !inside(row.partner, units);
    }), state->legal.end());
}

// Reduces a reward view root's token map to the actor's view.
void ActorMap(const DecisionRow& decision, TokenMap* map)
{
    if (decision.reward_view == 0) return;
    const i16 tiles = static_cast<i16>(decision.actor_tiles);
    const i16 units = static_cast<i16>(decision.actor_units);
    const i16 cities = static_cast<i16>(decision.actor_cities);
    map->tilePlots.resize(std::min<size_t>(map->tilePlots.size(), decision.actor_tiles));
    map->units.resize(std::min<size_t>(map->units.size(), decision.actor_units));
    map->cities.resize(std::min<size_t>(map->cities.size(), decision.actor_cities));
    map->sidePlayers.resize(std::min<size_t>(map->sidePlayers.size(), decision.actor_sides));
    // Drops the entries of a token map whose token lies past the actor's prefix.
    const auto trim = [](auto* entries, i16 count)
    {
        for (auto entry = entries->begin(); entry != entries->end();)
            entry = entry->second >= count ? entries->erase(entry) : std::next(entry);
    };
    trim(&map->tileByPlot, tiles);
    trim(&map->unitByRef, units);
    trim(&map->cityByRef, cities);
    map->dangerSources.erase(std::remove_if(map->dangerSources.begin(), map->dangerSources.end(),
        [&](const DangerSourceToken& source) { return source.token >= (source.kind == ENTITY_UNIT ? units : cities); }),
        map->dangerSources.end());
}
#endif

// Re-encodes the actor's reach, and for an attack its attack options, at the parent and returns the gold of the
// row the command took. A sweep matches only a sweep row, so it never reads a strike's city plunder; a city capture
// is a melee kill whose row already holds the capture gold, as a melee kill onto a camp holds its
// entry gold. A move takes its destination's entry gold unless the plan already took that reward.
f32 LocalTokenAdapter::StepGold(const CvTacticalPosition& parent, const STacticalAssignment& assignment) const
{
    const eUnitAssignmentType type = assignment.eAssignmentType;
    const bool sweep = type == A_AIRSWEEP;
    const bool move = EntersPlot(type) && !IsAttackMove(type);
    if (type != A_PILLAGE && !sweep && !move && !IsAttackMove(type)) return 0.0f;
    const i16 token = map_.UnitOf(UnitRef{ player_, assignment.iUnitID });
    size_t participant = map_.participants.size();
    for (size_t index = 0; index < map_.participants.size(); ++index)
        if (map_.participants[index] == token) participant = index;
    if (token < 0 || participant == map_.participants.size()) return 0.0f;
    // A move's entry gold depends only on its unit and destination, as the reach row's does, so it needs no reach.
    if (move)
    {
        const CvPlot* plot = GC.getMap().plotByIndex(assignment.iToPlotIndex);
        if (plot == 0 || goldScale_ <= 0.0 || SpentPlots(parent).count(assignment.iToPlotIndex) != 0)
            return 0.0f;
        return static_cast<f32>(ExpectedCampGold(*ActorUnit(units_[token].ref), *plot) / goldScale_);
    }
    const_cast<CvTacticalPosition&>(parent).updateMovePlotsIfRequired();
    TokenState scratch;
    if (!EncodeReach(participant, parent, &scratch.reach, 0)) return 0.0f;
    std::sort(scratch.reach.begin(), scratch.reach.end(), [](const ReachRow& left, const ReachRow& right)
    {
        return left.tile < right.tile;
    });
    const i16 target = map_.TileOf(assignment.iToPlotIndex);
    if (type == A_PILLAGE)
    {
        for (size_t index = 0; index < scratch.reach.size(); ++index)
            if (scratch.reach[index].tile == target) return scratch.reach[index].pillage_gold;
        return 0.0f;
    }
    EncodeAttackOptions(parent, BuildReachSpans(scratch.reach, units_.size()), &scratch, token);
    const i16 origin = assignment.eMoveType == MS_AIR ? -1 : map_.TileOf(assignment.iFromPlotIndex);
    for (size_t index = 0; index < scratch.attackOptions.size(); ++index)
    {
        const AttackOptionRow& row = scratch.attackOptions[index];
        if (row.origin == origin && row.target == target && ((row.flags & ATTACK_SWEEP) != 0) == sweep) return row.gold;
    }
    return 0.0f;
}

// Walks the node's ancestors back to the root. Each step's own assignments are the ones its node added to its
// parent's history, and each pillage, attack, or move among them adds the gold the parent showed for it.
void LocalTokenAdapter::FillPlanGold(const CvTacticalPosition& node) const
{
    planGold_.clear();
    const TeamTypes team = GET_PLAYER(static_cast<PlayerTypes>(player_)).getTeam();
    // Answers whether an assignment can earn gold: a pillage, an attack or sweep, or an entry onto a known camp.
    const auto earning = [&](const STacticalAssignment& assignment)
    {
        const eUnitAssignmentType type = assignment.eAssignmentType;
        if (type == A_PILLAGE || type == A_AIRSWEEP || IsAttackMove(type)) return true;
        const CvPlot* plot = EntersPlot(type) ? GC.getMap().plotByIndex(assignment.iToPlotIndex) : 0;
        return plot != 0 && EntryRewardPlot(*plot, team);
    };
    for (const CvTacticalPosition* child = &node; child != root_ && child->getParent() != 0; child = child->getParent())
    {
        const CvTacticalPosition& parent = *child->getParent();
        const std::vector<STacticalAssignment>& history = child->getAssignments();
        const size_t inherited = parent.getAssignments().size();
        bool earns = false;
        for (size_t index = inherited; index < history.size(); ++index) earns = earns || earning(history[index]);
        if (!earns) continue;
        std::vector<i32> key;
        key.reserve(history.size() * 4);
        for (size_t index = 0; index < history.size(); ++index)
        {
            const STacticalAssignment& assignment = history[index];
            key.push_back(assignment.eAssignmentType);
            key.push_back(assignment.iUnitID);
            key.push_back(assignment.iFromPlotIndex);
            key.push_back(assignment.iToPlotIndex);
            if (index < inherited) continue;
            if (!earning(assignment)) continue;
            std::map<std::vector<i32>, f32>::const_iterator found = stepGold_.find(key);
            if (found == stepGold_.end()) found = stepGold_.insert(std::make_pair(key, StepGold(parent, assignment))).first;
            const i16 token = map_.UnitOf(UnitRef{ player_, assignment.iUnitID });
            if (token >= 0) planGold_[token] += found->second;
        }
    }
}

// Walks the plan's strikes and sweeps by aircraft. Each uses up one interception of the interceptor the search picks on
// the position before it, as native applyAirInterception does, and a sweep's damage goes to that same interceptor. A sweep
// that met none uses up nothing, and its damage goes to each of its victims on the ground.
void LocalTokenAdapter::FillInterceptions(const CvTacticalPosition& node) const
{
    interceptions_.clear();
    if (!MOD_VOX_TACTICAL_AIR_SEARCH) return;
    for (const CvTacticalPosition* child = &node; child != root_ && child->getParent() != 0; child = child->getParent())
    {
        const CvTacticalPosition& parent = *child->getParent();
        const std::vector<STacticalAssignment>& history = child->getAssignments();
        for (size_t index = parent.getAssignments().size(); index < history.size(); ++index)
        {
            const STacticalAssignment& step = history[index];
            const bool sweep = step.eAssignmentType == A_AIRSWEEP;
            if (!sweep && !(step.eMoveType == MS_AIR &&
                (step.eAssignmentType == A_RANGEATTACK || step.eAssignmentType == A_RANGEKILL))) continue;
            const CvUnit* aircraft = ActorUnit(UnitRef{ player_, step.iUnitID });
            if (aircraft == 0) continue;
            const CvPlot* target = GC.getMap().plotByIndex(step.iToPlotIndex);
            const CvUnit* interceptor = TacticalAIHelpers::GetBestInterceptorInPosition(target, aircraft, parent);
            if (interceptor == 0)
            {
                std::vector<std::pair<const CvUnit*, int> > victims;
                if (sweep) TacticalAIHelpers::GetUnopposedSweepVictims(aircraft, target, parent, victims);
                for (size_t hit = 0; hit < victims.size(); ++hit)
                {
                    const CvUnit& victim = *victims[hit].first;
                    interceptions_[UnitRef{ static_cast<i8>(victim.getOwner()), victim.GetID() }].damage +=
                        step.unitDamage.GetValue(victim.GetID());
                }
                continue;
            }
            InterceptionTally& tally = interceptions_[UnitRef{ static_cast<i8>(interceptor->getOwner()), interceptor->GetID() }];
            ++tally.used;
            if (sweep) tally.damage += step.unitDamage.GetValue(interceptor->GetID());
        }
    }
}

// Our participants read the node's stats, and one the node has lost is dead. An enemy follows the plan's steps: it takes
// the damage of every certain strike on or next to its plot, as far as native splash reaches, and of the sweeps that hit
// it, and moves with a predicted retreat. An enemy civilian is gone once one of ours enters its plot. No plan hurts anyone
// else. A captured city destroys the foreign units in it, and what a transport carries sails and dies with it, as in
// native CvUnit::setXY and CvUnit::kill.
const LocalTokenAdapter::UnitCondition& LocalTokenAdapter::ConditionAt(const CvTacticalPosition& node,
    const CvUnit& unit) const
{
    const UnitRef ref = { static_cast<i8>(unit.getOwner()), unit.GetID() };
    const std::map<UnitRef, UnitCondition>::const_iterator known = conditions_.find(ref);
    if (known != conditions_.end()) return known->second;
    const CvUnit* transport = unit.getTransportUnit();
    const UnitCondition* base = transport != 0 ? &ConditionAt(node, *transport) : 0;
    UnitCondition now = { base != 0 ? base->plot : unit.plot()->GetPlotIndex(), 0, false, false };
    const bool owned = ref.owner == player_;
    if (owned && root_->GetUnitStats(ref.id) != 0)
    {
        const SUnitStats* stats = node.GetUnitStats(ref.id);
        now.plot = stats != 0 ? ActorPlot(node, unit, *stats) : LastAssignedPlot(node, ref.id, unit.plot()->GetPlotIndex());
        now.damage = stats != 0 ? stats->iSelfDamage : 0;
        now.killed = stats == 0;
    }
    else if (!owned && GET_PLAYER(static_cast<PlayerTypes>(player_)).IsAtWarWith(unit.getOwner()))
    {
        const std::map<UnitRef, InterceptionTally>::const_iterator tally = interceptions_.find(ref);
        if (tally != interceptions_.end()) now.damage = tally->second.damage;
        const bool civilian = unit.IsCivilianUnit() && !unit.isTrade();
        const std::vector<STacticalAssignment>& assignments = node.getAssignments();
        for (size_t index = 0; index < assignments.size(); ++index)
        {
            const STacticalAssignment& step = assignments[index];
            const int dealt = step.bUncertain || step.eAssignmentType == A_AIRSWEEP ? 0 : step.unitDamage.GetValue(ref.id);
            if (dealt != 0 && plotDistance(*GC.getMap().plotByIndex(now.plot),
                *GC.getMap().plotByIndex(step.iToPlotIndex)) <= 1) now.damage += dealt;
            // Entry removes an enemy civilian even if the captor later leaves the plot.
            if (civilian && step.iToPlotIndex == now.plot && EntersPlot(step.eAssignmentType)) now.killed = true;
            if (step.escape == STacticalAssignment::NONE || step.escapeID != ref.id ||
                static_cast<i8>(step.escapeOwner) != ref.owner) continue;
            now.escaped = true;
            if (step.iEscapePlotIndex >= 0) now.plot = step.iEscapePlotIndex;
        }
    }
    now.killed = now.killed || now.damage >= unit.GetCurrHitPoints() || (base != 0 && base->killed) ||
        (!owned && capturedCities_.count(now.plot) != 0);
    if (now.killed) now.damage = unit.GetCurrHitPoints();
    return conditions_.insert(std::make_pair(ref, now)).first->second;
}

// Walks each shown route's steps in order over the units on their plots at the node: the actor tokens where the
// node puts them, then the units no plan moves and the node does not kill. Trade movement meets only a plot's first
// defender in native unit order (IsTradeStepDefender, isBeforeUnitCycle), and that unit takes the route when it can
// plunder it (PlundersTradeStep). The first step whose plot has such a taker claims the route, and every later step is
// shadowed; off-crop steps count, so a claim there still shadows the rows. A row's gold is the plunder gold its taker
// would get, or with none there the acting player's, without a raider bonus. Each enemy route a unit of ours claims adds its gold to that unit's intercept
// gold once. Only units the acting team sees claim, so remembered tokens do not, and a route whose origin or
// destination city the node captures has no rows, since the capture cancels it.
void LocalTokenAdapter::EncodeTradeSteps(const CvTacticalPosition& node, TokenState* state) const
{
    interceptGold_.clear();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    tradeClaims_.clear();
    actorPlots_.clear();
#endif
    if (routes_.empty()) return;
    std::map<i32, std::vector<const CvUnit*> > occupants;
    for (size_t token = 0; token < decision_.actor_units; ++token)
    {
        if (units_[token].remembered) continue;
        const CvUnit* unit = ActorUnit(units_[token].ref);
        const UnitCondition& now = ConditionAt(node, *unit);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        if (TradeClaimTraceOn() && units_[token].ref.owner == player_) actorPlots_.push_back(ActorPlotTrace{ units_[token].ref, now.plot, !now.killed });
#endif
        if (!now.killed) occupants[now.plot].push_back(unit);
    }
    for (std::map<i32, std::vector<const CvUnit*> >::const_iterator entry = stepOccupants_.begin();
        entry != stepOccupants_.end(); ++entry)
        occupants[entry->first].insert(occupants[entry->first].end(), entry->second.begin(), entry->second.end());
    const int actingEra = GET_PLAYER(static_cast<PlayerTypes>(player_)).GetCurrentEra();
    // Returns the plot's first defender against the route's trade unit when it would take the route, or null.
    const auto plunderer = [&](const RouteFacts& route, i32 plot) -> const CvUnit*
    {
        const std::map<i32, std::vector<const CvUnit*> >::const_iterator found = occupants.find(plot);
        const CvPlot* facade = GC.getMap().plotByIndex(plot);
        if (found == occupants.end() || facade == 0) return 0;
        const CvUnit* defender = 0;
        for (const CvUnit* unit : found->second)
        {
            if (ConditionAt(node, *unit).killed) continue;
            if (::IsTradeStepDefender(unit, facade, route.team) && (defender == 0 || isBeforeUnitCycle(unit, defender)))
                defender = unit;
        }
        return defender != 0 && PlundersTradeStep(*defender, *facade, route.team) ? defender : 0;
    };
    // Returns the route's plunder gold over the gold scale for a plunderer, or for none the acting player's.
    const auto gold = [&](const RouteFacts& route, const CvUnit* unit) -> f32
    {
        if (goldScale_ <= 0.0) return 0.0f;
        const int era = unit != 0 ? GET_PLAYER(unit->getOwner()).GetCurrentEra() : actingEra;
        return static_cast<f32>(TradeRoutePlunderGold(route.domain, era, unit != 0 && unit->isHighSeaRaiderUnit()) /
            goldScale_);
    };
    for (const RouteFacts& route : routes_)
    {
        if (route.Cut(capturedCities_)) continue;
        size_t claim = route.plots.size();
        const CvUnit* claimant = 0;
        for (size_t step = 0; step < route.plots.size() && claimant == 0; ++step)
            if ((claimant = plunderer(route, route.plots[step])) != 0) claim = step;
        for (size_t step = 0; step < route.plots.size(); ++step)
        {
            if (route.tiles[step] < 0) continue;
            TradeStepRow row;
            std::memset(&row, 0, sizeof(row));
            row.trader = route.trader;
            row.tile = route.tiles[step];
            row.order = ClampUnsigned<u8>(static_cast<long long>(step) + 1, 255);
            row.gold = gold(route, step == claim ? claimant : plunderer(route, route.plots[step]));
            u8 flags = route.own ? TRADE_STEP_OWN : 0;
            if (step == claim) flags |= TRADE_STEP_CLAIMS;
            else if (step > claim) flags |= TRADE_STEP_SHADOWED;
            row.flags = flags;
            state->tradeSteps.push_back(row);
        }
        if (route.own || claimant == 0) continue;
        const UnitRef claimantRef = { static_cast<i8>(claimant->getOwner()), claimant->GetID() };
        const i16 token = claimantRef.owner == player_ ? map_.UnitOf(claimantRef) : static_cast<i16>(-1);
        // Only a unit the request commands earns the gold for the request's group.
        const bool actor = token >= 0 && token < static_cast<i16>(decision_.actor_units) && units_[token].participant;
        const f32 intercept = actor ? gold(route, claimant) : 0.0f;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        if (TradeClaimTraceOn())
            tradeClaims_.push_back(TradeClaimTrace{ route.connection, static_cast<u32>(claim), route.plots[claim],
                claimantRef, intercept });
#endif
        if (actor) interceptGold_[token] += intercept;
    }
    std::sort(state->tradeSteps.begin(), state->tradeSteps.end(), [](const TradeStepRow& left, const TradeStepRow& right)
    {
        if (left.trader != right.trader) return left.trader < right.trader;
        if (left.tile != right.tile) return left.tile < right.tile;
        return left.order < right.order;
    });
}

// Builds one contiguous [first, last) reach range per unit token from rows sorted by (unit, tile).
// A token without reach keeps the empty range at the front.
// EncodeReach supplies only valid unit tokens, and unitCount is the size of units_.
std::vector<LocalTokenAdapter::ReachSpan> LocalTokenAdapter::BuildReachSpans(const std::vector<ReachRow>& reach,
    size_t unitCount)
{
    std::vector<ReachSpan> spans(unitCount, ReachSpan{ 0, 0 });
    size_t row = 0;
    while (row < reach.size())
    {
        size_t last = row + 1;
        while (last < reach.size() && reach[last].unit == reach[row].unit) ++last;
        ReachSpan& span = spans[static_cast<size_t>(reach[row].unit)];
        span.first = row;
        span.last = last;
        row = last;
    }
    return spans;
}

// A planned melee kill on a city changes ownership and removes the defending units.
static std::set<i32> CapturedCities(const CvTacticalPosition& node)
{
    std::set<i32> capturedCities;
    const std::vector<STacticalAssignment>& assignments = node.getAssignments();
    for (size_t index = 0; index < assignments.size(); ++index)
        if (assignments[index].eAssignmentType == A_MELEEKILL)
        {
            const CvPlot* plot = GC.getMap().plotByIndex(assignments[index].iToPlotIndex);
            if (plot != 0 && plot->isCity()) capturedCities.insert(assignments[index].iToPlotIndex);
        }
    return capturedCities;
}

// Work out what the whole node decides once, and forget the last node's units.
void LocalTokenAdapter::StartNode(const CvTacticalPosition& node) const
{
    capturedCities_ = CapturedCities(node);
    conditions_.clear();
    FillInterceptions(node);
}

// Use the same damage, movement and visibility rules as the actor rows, even on a reward root.
bool LocalTokenAdapter::ProjectActors(const CvTacticalPosition& node, TokenState* projection, std::string* reason) const
{
    StartNode(node);
    projection->units.resize(decision_.actor_units);
    for (size_t i = 0; i < projection->units.size(); ++i)
        if (!EncodeUnit(i, node, false, &projection->units[i], reason, true)) return false;
    projection->cities.resize(decision_.actor_cities);
    for (size_t i = 0; i < projection->cities.size(); ++i)
        projection->cities[i] = EncodeCity(i, node, false);
    return true;
}

// Encodes one node with edge rows in loader key order. Legal order is also the node's row order.
bool LocalTokenAdapter::Encode(const CvTacticalPosition& node, const std::vector<PolicyCommand>& legal, bool endOfPlanLegal,
    TokenState* out, std::string* reason, EncodeSections* sections) const
{
    if (out == 0 || context_ == 0)
    {
        if (reason != 0) *reason = "local-tokens-not-begun";
        return false;
    }
    EncodeSectionTimer timer(sections);
    timer.Next(ENCODE_ADJACENCY);
    *out = TokenState();
    out->adjacencyModifiers = adjacencyModifiers_;
    timer.Next(ENCODE_SETUP);
    // The gates stay off for the whole encoding. A reach fill here, when no walk primed the cache,
    // then leaves the safe-plot count empty as the validator's fill does, so attack options keep
    // the attacks the mask keeps. The fill itself changes no node state the search reads.
    PreferenceGateScope gates;
    const_cast<CvTacticalPosition&>(node).updateMovePlotsIfRequired();
    FillPlanGold(node);
    StartNode(node);
    // Trade claims come first: the unit rows carry the intercept gold they find.
    timer.Next(ENCODE_TRADE);
    EncodeTradeSteps(node, out);
    timer.Next(ENCODE_TILES);
    for (size_t token = 0; token < tiles_.size(); ++token) out->tiles.push_back(EncodeTile(token, node, false));
    timer.Next(ENCODE_UNITS);
    for (size_t token = 0; token < units_.size(); ++token)
    {
        UnitRow row;
        if (!EncodeUnit(token, node, false, &row, reason)) return false;
        out->units.push_back(row);
    }
    timer.Next(ENCODE_CITIES);
    for (size_t token = 0; token < cities_.size(); ++token)
        out->cities.push_back(EncodeCity(token, node, false));
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (decision_.reward_view != 0)
    {
        timer.Next(ENCODE_TRUTH);
        if (!EncodeTruth(node, out, reason)) return false;
    }
#endif
    timer.Next(ENCODE_REACH);
    for (size_t participant = 0; participant < map_.participants.size(); ++participant)
        if (!ConditionAt(node, *ActorUnit(units_[map_.participants[participant]].ref)).killed &&
            !EncodeReach(participant, node, &out->reach, reason)) return false;
    std::sort(out->reach.begin(), out->reach.end(), [](const ReachRow& left, const ReachRow& right)
    {
        return left.unit != right.unit ? left.unit < right.unit : left.tile < right.tile;
    });
    const std::vector<ReachSpan> reachSpans = BuildReachSpans(out->reach, units_.size());
    timer.Next(ENCODE_ATTACK);
    EncodeAttackOptions(node, reachSpans, out);
    timer.Next(ENCODE_EXPOSURE);
    if (!EncodeExposure(node, reachSpans, out, reason)) return false;
    timer.Next(ENCODE_LEGAL_ROWS);
    for (size_t index = 0; index < legal.size(); ++index)
    {
        LegalRow row;
        if (!CommandToLegal(legal[index], &row))
        {
            if (reason != 0) *reason = "local-tokens-legal-operand-outside-tokens";
            return false;
        }
        out->legal.push_back(row);
    }
    if (endOfPlanLegal)
    {
        LegalRow row = { kLegalEndOfPlan, -1, -1, -1 };
        out->legal.push_back(row);
    }
    std::sort(out->legal.begin(), out->legal.end(), [](const LegalRow& left, const LegalRow& right)
    {
        if (left.kind != right.kind) return left.kind < right.kind;
        if (left.actor != right.actor) return left.actor < right.actor;
        if (left.tile != right.tile) return left.tile < right.tile;
        return left.partner < right.partner;
    });
    out->legal.erase(std::unique(out->legal.begin(), out->legal.end(), [](const LegalRow& left, const LegalRow& right)
    {
        return left.kind == right.kind && left.actor == right.actor && left.tile == right.tile && left.partner == right.partner;
    }), out->legal.end());
    return true;
}

// Maps one command to its label row; every operand must resolve to a token.
bool LocalTokenAdapter::CommandToRow(const PolicyCommand& command, u16 step, CommandRow* row) const
{
    if (row == 0 || !IsPolicyCommandKind(command.kind)) return false;
    std::memset(row, 0, sizeof(*row));
    row->step = step;
    row->kind = command.kind;
    row->actor = map_.UnitOf(command.actor);
    row->destination = -1;
    row->partner = -1;
    row->partner_destination = -1;
    row->target = -1;
    if (row->actor < 0) return false;
    if (command.kind == POLICY_COMMAND_MOVE || command.kind == POLICY_COMMAND_SWAP)
    {
        row->destination = map_.TileOf(command.destinationPlot);
        if (row->destination < 0) return false;
    }
    if (command.kind == POLICY_COMMAND_SWAP)
    {
        row->partner = map_.UnitOf(command.swapPartner);
        row->partner_destination = map_.TileOf(command.swapPartnerDestination);
        if (row->partner < 0 || row->partner_destination < 0) return false;
    }
    if (command.kind == POLICY_COMMAND_MELEE_ATTACK || command.kind == POLICY_COMMAND_RANGED_ATTACK ||
        command.kind == POLICY_COMMAND_AIR_SWEEP)
    {
        row->target = map_.TileOf(command.targetPlot);
        if (row->target < 0) return false;
    }
    return true;
}

// Maps one legal command to its mask row: the move destination or attack target in tile, and the
// swap partner in partner.
bool LocalTokenAdapter::CommandToLegal(const PolicyCommand& command, LegalRow* row) const
{
    CommandRow full;
    if (row == 0 || !CommandToRow(command, 0, &full)) return false;
    row->kind = full.kind;
    row->actor = full.actor;
    row->tile = command.kind == POLICY_COMMAND_MOVE ? full.destination : full.target;
    row->partner = full.partner;
    return true;
}

// Maps one mask row back to the command it names at a node; a swap's destinations follow from the
// two participants' node plots.
bool LocalTokenAdapter::RowToCommand(const CvTacticalPosition& node, const LegalRow& row, PolicyCommand* command) const
{
    if (command == 0 || !IsPolicyCommandKind(row.kind) || row.actor < 0 ||
        static_cast<size_t>(row.actor) >= map_.units.size()) return false;
    *command = PolicyCommand();
    command->kind = row.kind;
    command->actor = map_.units[row.actor];
    if (row.kind == POLICY_COMMAND_MOVE || row.kind == POLICY_COMMAND_MELEE_ATTACK || row.kind == POLICY_COMMAND_RANGED_ATTACK ||
        row.kind == POLICY_COMMAND_AIR_SWEEP)
    {
        if (row.tile < 0 || static_cast<size_t>(row.tile) >= map_.tilePlots.size()) return false;
        if (row.kind == POLICY_COMMAND_MOVE) command->destinationPlot = map_.tilePlots[row.tile];
        else command->targetPlot = map_.tilePlots[row.tile];
    }
    if (row.kind == POLICY_COMMAND_SWAP)
    {
        if (row.partner < 0 || static_cast<size_t>(row.partner) >= map_.units.size()) return false;
        command->swapPartner = map_.units[row.partner];
        const SUnitStats* actor = node.GetUnitStats(command->actor.id);
        const SUnitStats* partner = node.GetUnitStats(command->swapPartner.id);
        if (actor == 0 || partner == 0) return false;
        command->destinationPlot = partner->iPlotIndex;
        command->swapPartnerDestination = actor->iPlotIndex;
    }
    return true;
}

} // namespace localTokens
