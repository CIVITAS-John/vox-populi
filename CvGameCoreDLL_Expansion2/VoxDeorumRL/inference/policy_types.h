// Installed from simulator/include/replica/policy_types.h. Edit that source, then reinstall.

#pragma once

// Keeps a placement held for this scope and leaves an existing hold on the position intact.
struct ScopedPlacementHold
{
    // Acquires the placement only when the caller has not already held this position.
    explicit ScopedPlacementHold(const CvTacticalPosition& position) : held_(!gTactPosStorage.isHeld(position))
    {
        if (held_) gTactPosStorage.holdPlacement(position);
    }
    // Releases only the hold this scope acquired.
    ~ScopedPlacementHold()
    {
        if (held_) gTactPosStorage.releasePlacement();
    }

private:
    // Keeps the acquired hold in one scope.
    ScopedPlacementHold(const ScopedPlacementHold&) = delete;
    // Prevents transferring ownership of an active hold through assignment.
    ScopedPlacementHold& operator=(const ScopedPlacementHold&) = delete;
    bool held_;
};

// Version of the service-local policy command grammar. Fixture and demonstration conversion
// keys off this version; the commands themselves never cross a block boundary.
const u32 kPolicyCommandGrammarVersion = 3;

// The target distance native tactical search prunes reach to: the native target distance plus two plots
// of maneuver space around each enemy. Every legal destination lies inside it, and the token crop is
// sized from it.
const int kSearchAreaDistance = TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 2;

// Identifies the command families one runtime caller permits. The mask applies to each
// command's derived native assignments before support placement or execution.
enum PolicyActionFamily
{
    POLICY_ACTION_MOVEMENT = 1U << 0,
    POLICY_ACTION_SWAP = 1U << 1,
    POLICY_ACTION_COMBAT = 1U << 2,
    POLICY_ACTION_PILLAGE = 1U << 3,
    POLICY_ACTION_FINISH = 1U << 4,
    POLICY_ACTION_ALL = POLICY_ACTION_MOVEMENT | POLICY_ACTION_SWAP | POLICY_ACTION_COMBAT |
        POLICY_ACTION_PILLAGE | POLICY_ACTION_FINISH
};

// Returns the caller capability needed by one native assignment kind, zero for control
// entries, or UINT_MAX when the assignment kind is outside the supported grammar.
u32 AssignmentActionFamily(eUnitAssignmentType kind);

// Answers whether a plot lies in the native search area: within the target distance limit native
// search prunes reach to, by the target distances last prepared. Native search never moves a unit
// to a plot outside it.
bool InSearchArea(i32 plotIndex, DomainTypes domain);

// Collects the plots in the search area a unit could stand on this turn: its own plot, the native
// search's reach walk, and the walk that ignores enemies and zones of control. The unblocked walk
// keeps a path into the area that opens only after a kill; the native walk keeps plots the unblocked
// one skips, such as plots holding our own units or an enemy city a move can take. Without a set it
// stops at the first such plot. Returns whether any plot was found. Node walk admission and the
// local token crop both read this, so they agree on who can reach the battle. Target distances must
// be prepared.
bool SearchAreaReach(const CvUnit* unit, std::set<i32>* plots);

// One policy command kind. The kinds mirror the native assignment grammar slice Stage 1
// supports; support actors stay under shared support placement with no command of their own.
// An aircraft strikes with a ranged attack, sweeps with an air sweep, and patrols with a fighter,
// all from its base. Value 7 is the decision grammar's end-of-plan stop label, which is no command.
enum PolicyCommandKind
{
    POLICY_COMMAND_MOVE = 0,
    POLICY_COMMAND_SWAP = 1,
    POLICY_COMMAND_MELEE_ATTACK = 2,
    POLICY_COMMAND_RANGED_ATTACK = 3,
    POLICY_COMMAND_PILLAGE = 4,
    POLICY_COMMAND_FINISH = 5,
    POLICY_COMMAND_AIR_SWEEP = 6,
    POLICY_COMMAND_PATROL = 8
};

// Answers whether a value names an actor command, which the stop label does not.
inline bool IsPolicyCommandKind(u8 kind)
{
    return kind <= POLICY_COMMAND_AIR_SWEEP || kind == POLICY_COMMAND_PATROL;
}

// One ordered policy command. Operand fields are kind-specific; every effect, score, and
// resource value is derived from the speculative state after the preceding commands.
struct PolicyCommand
{
    // Creates a zeroed finish-shaped command; every fixture sets its fields explicitly.
    PolicyCommand() : kind(POLICY_COMMAND_FINISH), actor(), destinationPlot(-1), swapPartner(), swapPartnerDestination(-1), targetPlot(-1) {}
    // The command kind as a PolicyCommandKind value.
    u8 kind;
    // The acting participant, owner-qualified and owned by the request player.
    UnitRef actor;
    // Move destination, or the actor's destination for a swap.
    i32 destinationPlot;
    // The vacating friendly participant of a swap.
    UnitRef swapPartner;
    // The swap partner's destination, which must be the actor's current plot.
    i32 swapPartnerDestination;
    // The target plot of a melee or ranged attack, or the plot an air sweep flies over.
    i32 targetPlot;
};

// Answers whether two commands name the same kind and operands.
inline bool operator==(const PolicyCommand& lhs, const PolicyCommand& rhs)
{
    return lhs.kind == rhs.kind && lhs.actor == rhs.actor && lhs.destinationPlot == rhs.destinationPlot &&
        lhs.swapPartner == rhs.swapPartner && lhs.swapPartnerDestination == rhs.swapPartnerDestination &&
        lhs.targetPlot == rhs.targetPlot;
}

// The service-local ordered command list. List order is execution order.
struct PolicyCommandList
{
    // Creates an empty list at the current grammar version.
    PolicyCommandList() : grammarVersion(kPolicyCommandGrammarVersion) {}
    // The grammar version this list was written against.
    u32 grammarVersion;
    // The ordered commands.
    std::vector<PolicyCommand> commands;
};

// Reports why a decision operation produced no plan. Malformed shape, game-rule rejection,
// capacity, restart, completion, and support failures stay distinguishable.
enum DecisionStatus
{
    DECISION_OK = 0,
    // The applied request carries no usable search caller context.
    DECISION_MISSING_SEARCH_CONTEXT = 1,
    // A named unit does not resolve to an admitted participant.
    DECISION_MISSING_PARTICIPANT = 2,
    // A command's shape, ownership, or operand is invalid.
    DECISION_MALFORMED_COMMAND = 4,
    // A command fails a game-rule check, the target-distance rule, or the caller's allowed
    // command families at its command index.
    DECISION_ILLEGAL_COMMAND = 5,
    // The actor cannot act: unusable, already ended, or predicted dead.
    DECISION_UNIT_UNUSABLE = 6,
    // Commands remain after a transition that requires a refreshed decision.
    DECISION_RESTART_REQUIRED = 7,
    // A command would finalize or exhaust an actor below the requested movement reserve.
    DECISION_COMPLETION_RESERVE = 8,
    // Under return-to-start, a finalized or exhausted actor would be away from its start plot.
    DECISION_COMPLETION_POSITION = 9,
    // Support placement cannot establish an executable combined sequence.
    DECISION_SUPPORT_FAILURE = 10,
    // An arena, assignment, or replay capacity is exhausted.
    DECISION_CAPACITY = 11,
    // No admitted participant is available to the tactical search, as with a lone support
    // unit, so the engagement holds no decision.
    DECISION_NO_ACTING_UNIT = 13,
    // Every admitted participant is handed back to native: none can reach the search area or act
    // from its root plot, so native search can only block them all.
    DECISION_ALL_HANDED_BACK = 14
};

// Names the failing command and a stable reason for harness diagnostics.
struct DecisionFailure
{
    // Creates a zeroed failure so diagnostics never read uninitialized fields.
    DecisionFailure() : status(DECISION_OK), commandIndex(0), unit(), reason("") {}
    // Answers whether the adapter rejected an actor because its forecast predicts death.
    bool ActorPredictedDead() const;
    // Answers whether the adapter rejected a finish because the aircraft already stood down with
    // its group's leader.
    bool ActorStoodDownWithGroup() const;
    // The failure classification.
    DecisionStatus status;
    // The index of the first unvalidated or rejected command.
    u32 commandIndex;
    // The unit at fault, or a zeroed reference when none applies.
    UnitRef unit;
    // Stable diagnostic text owned by the simulator.
    const char* reason;
};

// One contiguous run of a command's assignments. Support can split a command into several runs.
struct CommandProvenance
{
    // The command's index in the policy list.
    u32 commandIndex;
    // First combined-list assignment of this run.
    u32 assignmentFirst;
    // Number of consecutive assignments in this run.
    u32 assignmentCount;
};

// Owned result of one command expansion with shared support placement integrated.
struct ExpansionResult
{
    // The combined assignments in replay order, including initialization and control entries.
    std::vector<STacticalAssignment> assignments;
    // Owner-qualified unusable units; a successful policy expansion reports none.
    std::vector<UnitRef> unusableUnits;
    // True when the executable prefix ends with A_RESTART and the host must refresh.
    bool restartRequired;
    // Command-to-assignment provenance in host diagnostics.
    std::vector<CommandProvenance> provenance;
    // Actors removed by the combat forecast. Teacher replay omits their native closing rows.
    std::vector<UnitRef> predictedDead;
    // Support rows in replay order. Native can insert separate groups around combat actions.
    std::vector<u32> supportAssignmentIndices;
    // The units the walk handed back to native, filled once the walk began, even when a command
    // then fails. Each ends the combined assignments with an A_BLOCKED row.
    std::vector<UnitRef> handedBack;
};
// The ordered command prefixes excluded only on an unchanged repair root.
using RepairExclusions = std::vector<std::vector<PolicyCommand>>;

// Map a failed assignment to its supplied command, or UINT_MAX for native work.
u32 RejectedCommandIndex(const ExpansionResult& expansion, u32 assignment);

// Check actor membership and action families through the requested row limit.
DecisionStatus ValidateAssignmentAuthority(const std::vector<STacticalAssignment>& assignments,
    i8 owner, u32 families, const std::vector<UnitRef>& participants, DecisionFailure* failure, size_t rowLimit);

// The exact-route verdict for each root mover and destination, with null for an accepted move.
using RootMoveChecks = std::map<std::pair<i32, i32>, const char*>;
