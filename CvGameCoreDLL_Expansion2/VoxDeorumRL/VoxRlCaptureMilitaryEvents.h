// Installed from simulator/capture/VoxRlCaptureMilitaryEvents.h. Edit that source, then reinstall.

// Vox Deorum: military event evidence retained across capture segment boundaries.
#ifndef VOX_RL_CAPTURE_MILITARY_EVENTS_H
#define VOX_RL_CAPTURE_MILITARY_EVENTS_H

#include "VoxDeorumRL/schema/VoxRlSchema.generated.h"
#include <string>

class CvUnit;
class CvCity;
class CvPlot;
class CvCombatInfo;
struct VoxRlRequestData;
struct VoxRlCampaignData;

// Clears attachment-scoped lineage, buffered events, and economic intervals.
void VoxRlResetMilitaryEvents();
// Resolves the first observed identity, retained through replacement and transfer.
void VoxRlGetUnitLineage(const CvUnit& unit, int& owner, int& unitId);
// Associates subsequent events with the native actor, turn, and military boundary.
void VoxRlSetMilitaryEventContext(PlayerTypes actor, int phase, int turn);
// Allocates the next occurrence order shared by requests and native events.
unsigned int VoxRlTakeMilitaryEventOrder();
// Reads an actor's phase for the given turn without changing active event ownership.
int VoxRlGetMilitaryEventPhase(PlayerTypes actor, int turn);
// Allocates an actor's request order without changing active event ownership.
unsigned int VoxRlTakeMilitaryEventOrderFor(PlayerTypes actor, int turn);
// Retains initialized creation capabilities and optional replacement lineage.
void VoxRlNoteMilitaryUnitCreated(CvUnit& unit, int reason, const CvUnit* source);
// Buffers one successful camp placement before its defenders are created.
void VoxRlNoteBarbarianCampCreated(CvPlot& plot, int improvementType);
// Buffers one initialized barbarian spawn and its optional source camp.
void VoxRlNoteBarbarianUnitCreated(CvUnit& unit, CvPlot& source, bool fromCamp);
// Refreshes creation evidence after caller placement, conversion, and transport setup.
void VoxRlCompleteMilitaryUnit(CvUnit& unit, const CvUnit* source = NULL);
// Associates a completed city-created unit with its native source city.
void VoxRlNoteMilitaryCityArrival(CvUnit& unit, int cityOwner, int cityId);
// Finalizes an outside gift after its placement and granted capabilities are known.
void VoxRlNoteMilitaryGiftArrival(CvUnit& unit, PlayerTypes donor);
// Restores capture lineage when the original unit was removed before replacement.
void VoxRlCompleteMilitaryCapture(CvUnit& unit, PlayerTypes sourceOwner, int sourceUnitId);
// Retains the exiting unit's capabilities before an accepted gift or disband.
void VoxRlNoteMilitaryDeparture(CvUnit& unit, int receiver, int cause);
// Retains an accepted distance gift's source identity through its travel interval.
void VoxRlNoteMilitaryTransferStarted(CvUnit& unit, PlayerTypes receiver, int arrivalTurn);
// Connects a delivered or returned gift to its pending source identity.
void VoxRlCompleteMilitaryTransfer(CvUnit& unit, PlayerTypes donor, PlayerTypes receiver);
// Seeds outstanding gifts, leaving unavailable pre-attachment lineage explicitly absent.
void VoxRlCollectPendingMilitaryTransfers(PlayerTypes observer, VoxRlCampaignData& data);
// Records a native treasury change in the currently labelled military context.
void VoxRlNoteGoldChanged(PlayerTypes player, int amountTimes100);
// Separates the native maintenance charge from the external gold interval.
void VoxRlNoteMaintenanceCharged(PlayerTypes player, int amountTimes100);
// Reads the baseline retained at the native charge, before purchases alter the army.
bool VoxRlGetMilitaryMaintenanceBaseline(PlayerTypes player, int& chargeTimes100, int& baseRateTimes100, int& weightTimes100);
// Reads accrued external gold so the first future batch can exclude seeded effects.
bool VoxRlGetMilitaryEconomicInterval(PlayerTypes player, int& turn, int& externalGoldTimes100);
// Closes one actor's external economic interval at its next turn entry.
void VoxRlBeginMilitaryEconomicTurn(PlayerTypes player);
// Returns the owner of the unit or city in one combat role, or NO_PLAYER.
PlayerTypes VoxRlCombatOwner(const CvCombatInfo& info, BattleUnitTypes role);
// Notes one unit's damage change, or its death without a hit, for the innermost open damage scope.
void VoxRlNoteUnitDamage(const CvUnit& unit, int oldDamage);
// Notes one city's damage change, or its capture or destruction, for the innermost open damage scope.
void VoxRlNoteCityDamage(const CvCity& city, int oldDamage);
// Records the fight of a melee attack whose defender escaped, which opens no damage scope.
void VoxRlNoteEscapedAttack(bool enabled, const CvUnit& attacker, const CvUnit& defender, const CvPlot& target);
// Appends buffered evidence without changing the live WORLD replica. combats receives the observer's
// fights as a JSON array, identified under the attachment's generation.
bool VoxRlCollectMilitaryEvents(PlayerTypes observer, VoxRlRequestData& data,
    unsigned int generation = 0, std::string* combats = NULL);
// Consumes only the prefix accepted by the last successful collection.
void VoxRlCommitMilitaryEvents(PlayerTypes observer);

// Labels gold changes made by a supported military action, including nested yields.
class VoxRlMilitaryGoldScope
{
public:
    // Disabled scopes do no capture work.
    explicit VoxRlMilitaryGoldScope(bool enabled, int cause = 0);
    // Restores the enclosing classification.
    ~VoxRlMilitaryGoldScope();
private:
    bool m_enabled;
    int m_previousCause;
    VoxRlMilitaryGoldScope(const VoxRlMilitaryGoldScope&);
    VoxRlMilitaryGoldScope& operator=(const VoxRlMilitaryGoldScope&);
};

// One side of a fight: a unit by its owner and lineage, a city by its owner and plot.
struct VoxRlCombatant
{
    const char* kind; // "unit", "city" or "none"
    int owner;
    int lineageOwner;
    int lineageUnitId;
    int cityPlot;
};

// What a fight keeps from its opening, while both sides still exist.
struct VoxRlCombatParties
{
    const char* source; // "combat", "paradrop" or "overrun"; NULL when there is no fight to record
    const char* mission; // "sweep" or "bombing" for an air mission, else NULL
    int target;
    VoxRlCombatant attacker;
    VoxRlCombatant defender;
    VoxRlCombatant interceptor; // "none" unless one was selected against an air strike
    int interceptionDamage;
};

// Marks the fights resolved while it lives as part of one model plan, with the numbers that plan has
// in TacticalPredictions.csv. Engagement numbers start at one.
class VoxRlCombatPlanScope
{
public:
    // Sets the running plan.
    VoxRlCombatPlanScope(int command, int engagement, int attempt);
    // Leaves later fights without a plan.
    ~VoxRlCombatPlanScope();
private:
    VoxRlCombatPlanScope(const VoxRlCombatPlanScope&);
    VoxRlCombatPlanScope& operator=(const VoxRlCombatPlanScope&);
};

// Logs every unit and city whose hit points change in one fight, nuke, turn heal, or pillage
// (VoxRlDamageCause), so the grade can count losses and heals exactly. Native combat resolution,
// paradrop interception, unit reset, city turn healing, and pillage open one; a nested scope logs
// its own rows. Rows go to every admitted major, and a scope does no work when none is admitted.
// A fight or nuke that names its combatants also records one fight for the same majors.
class VoxRlDamageScope
{
public:
    // Opens a scope with its cause and sides; turn healing and pillage have no sides (NO_PLAYER).
    VoxRlDamageScope(bool enabled, int cause, PlayerTypes attacker, PlayerTypes defender);
    // Keeps a combat's units or cities and attacked plot. Call on opening, before anyone can die.
    void NoteCombat(const CvCombatInfo& info);
    // Keeps a paradrop interception's units and drop plot, with the paratrooper as attacker.
    void NoteParadrop(const CvUnit& paratrooper, const CvUnit& interceptor, const CvPlot& target);
    // Keeps the fighter and target plot of an air sweep that met no interceptor. It has no single defender.
    void NoteGroundSweep(const CvUnit& attacker, const CvPlot& target);
    // Writes one row per changed subject for every admitted major, then the fight, and restores
    // the enclosing scope.
    ~VoxRlDamageScope();
private:
    bool m_open;
    VoxRlDamageScope(const VoxRlDamageScope&);
    VoxRlDamageScope& operator=(const VoxRlDamageScope&);
};

// Records the victim of a hostile placement under the existing fight cause.
class VoxRlCivilianOverrunScope
{
public:
    // Snapshots the victim before kill can retire it and replace it with another unit.
    VoxRlCivilianOverrunScope(bool enabled, const CvUnit& victim, const CvUnit& mover);
    // Writes the loss and its fight only if the original unit was removed.
    ~VoxRlCivilianOverrunScope();
private:
    int m_unitId;
    RequestDamageRecord m_row;
    VoxRlCombatParties m_parties;
    VoxRlCivilianOverrunScope(const VoxRlCivilianOverrunScope&);
    VoxRlCivilianOverrunScope& operator=(const VoxRlCivilianOverrunScope&);
};

// Labels unit creations as upgrades when native creates a replacement under another reason, such
// as the goody-hut upgrade, which native creates as a gift before converting the old unit into it.
class VoxRlMilitaryUpgradeScope
{
public:
    // Disabled scopes do no capture work.
    explicit VoxRlMilitaryUpgradeScope(bool enabled);
    // Restores the enclosing classification.
    ~VoxRlMilitaryUpgradeScope();
private:
    bool m_enabled;
    VoxRlMilitaryUpgradeScope(const VoxRlMilitaryUpgradeScope&);
    VoxRlMilitaryUpgradeScope& operator=(const VoxRlMilitaryUpgradeScope&);
};

#endif
