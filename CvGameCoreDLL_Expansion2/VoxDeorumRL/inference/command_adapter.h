// Installed from simulator/src/replica/commands/command_adapter.h. Edit that source, then reinstall.

#pragma once

#include "policy_host.h"

#include <set>

// Drives the native position machinery for one ordered command walk. The extracted position
// declares this class a friend so the walk builds one arena child per accepted command through
// the native hooks instead of duplicating position bookkeeping. Every command runs through one
// check: side-effect-free rule checks and native scoring, then a native child trial that applies
// the assignments and checks the caller constraints on the child. Apply keeps the child; the
// legal mask removes it, so the parent node, the arenas, and the lookup caches stay as they were.
class VoxTacticalCommandAdapter
{
public:
    // Binds the adapter to one staged session context, its admitted participant set, the runtime
    // caller's allowed command families, and the session's route checks.
    VoxTacticalCommandAdapter(PolicyContext& context, const std::vector<const CvUnit*>& participants,
        u32 supportedFamilies, RootMoveChecks& rootMoveChecks,
        const STacticalMovementGate* movement);

    // Initializes the root position through the shared native setup sequence and records the
    // caller constraints and start plots. Returns the root or null when an arena slot is unavailable.
    CvTacticalPosition* InitializeRoot(eAggressionLevel aggression, CvPlot* target, bool targetDistanceRelevant,
        bool returnToStart, i32 saveMovement, DecisionFailure* failure);

    // Validates one command against the current chain position and advances the chain.
    DecisionStatus ExpandCommand(const PolicyCommand& command, u32 commandIndex, DecisionFailure* failure);

    // Lists every command ExpandCommand would accept at the current position, in participant
    // order. Fails only when an arena is exhausted.
    DecisionStatus LegalCommands(std::vector<PolicyCommand>* commands, u32 commandIndex, DecisionFailure* failure,
        const LegalTrial* observe);

    // Lists the commands one participant acts in, as LegalCommands lists them: the same commands
    // in the same order. A unit that is no participant, or is handed back, has none.
    DecisionStatus LegalCommandsOf(i32 unitId, std::vector<PolicyCommand>* commands, u32 commandIndex, DecisionFailure* failure);

    // Adds native finishes for exhausted actors at a normal plan end, before support placement.
    DecisionStatus FinishExhausted(u32 commandIndex, DecisionFailure* failure);

    // A committed fog move extends its parent's tactical plots.
    bool ChangesParent(const PolicyCommand& command) const
    {
        return command.kind == POLICY_COMMAND_MOVE && IsFogDestination(command);
    }

    // Returns the current chain position.
    CvTacticalPosition* position() const { return position_; }

    // Returns the actors expansion predicted dead, in first-death order.
    const std::vector<UnitRef>& deadActors() const { return deadActors_; }
    // Answers whether a transition appended a restart marker that ends the prefix.
    bool restartPending() const { return restartPending_; }
    // Returns the assignments the accepted commands produced, in production order.
    const std::vector<STacticalAssignment>& produced() const { return produced_; }
    // Returns where each command's produced assignments begin in the production order.
    const std::vector<size_t>& commandProducedFirst() const { return commandProducedFirst_; }

    // Answers whether one participant has a legal melee attack, ranged attack, pillage, or patrol at
    // the root, all of which act from its current plot.
    bool HasLegalAction(const CvUnit* unit);

    // Hides participants handed back to native from the legal commands, as actors and as swap
    // partners. They stay in the position.
    void HandBack(const std::vector<int>& unitIds) { handedBack_.insert(unitIds.begin(), unitIds.end()); }

private:
    // How a transition reaches the child position.
    enum TransitionMode
    {
        // Each assignment goes through the native addAssignment.
        TRANSITION_APPLY,
        // A finish of an available unit applies as A_FINISH_TEMP and is recorded as A_FINISH.
        TRANSITION_FINISH_TEMP,
        // A patrol applies as a finish of its one fighter, without a group stand-down, and is
        // recorded as A_AIRPATROL.
        TRANSITION_PATROL
    };

    // One command's native assignments, built and checked before any child exists.
    struct Transition
    {
        // Creates an empty transition.
        Transition() : count(0), scoredSlots(0), mode(TRANSITION_APPLY) {}
        // The scorer-built assignments in native order; a swap has two.
        STacticalAssignment assignments[2];
        // The unit each assignment moves, for diagnostics and the caller constraints.
        UnitRef units[2];
        // The number of assignments.
        size_t count;
        // Assignment arena slots the native scorers used, consumed when the command commits.
        u32 scoredSlots;
        // How the transition reaches the child.
        TransitionMode mode;
    };

    // Runs one command's checks and native child trial, keeping the child only when commit is set.
    DecisionStatus RunCommand(const PolicyCommand& command, u32 commandIndex, bool commit, DecisionFailure* failure,
        const LegalTrial* observe = nullptr);

    // Builds the transition for one command from side-effect-free checks and native scoring.
    DecisionStatus BuildTransition(const PolicyCommand& command, u32 commandIndex,
        Transition* transition, DecisionFailure* failure);

    // Answers whether a move names an explored or adjacent destination outside the tactical plots,
    // which the walk adds before checking the move.
    bool IsFogDestination(const PolicyCommand& command) const;

    // Resolves the acting unit's stats in the current position and rejects dead or ended
    // actors with distinct stable reasons.
    DecisionStatus ResolveActor(const PolicyCommand& command, u32 commandIndex, const SUnitStats** stats, DecisionFailure* failure);

    // Answers whether the actor already ended its simulated actions.
    bool HasEndedActions(int unitId) const;

    // Rejects a transition whose assignments the runtime caller does not allow.
    DecisionStatus CheckFamilies(const Transition& transition, u32 commandIndex, const UnitRef& actor,
        DecisionFailure* failure) const;

    // Applies the transition to a fresh arena child of the current position and checks the
    // caller constraints on it. On success the child stays linked and its results are reported.
    DecisionStatus TryTransition(const Transition& transition, u32 commandIndex, CvTacticalPosition** child,
        bool* restart, std::vector<int>* deaths, DecisionFailure* failure);

    // Checks movement reserve and return-to-start when a living actor finalizes or exhausts actions.
    DecisionStatus CheckCallerConstraints(const Transition& transition, CvTacticalPosition* child,
        const std::vector<int>& deaths, u32 commandIndex, DecisionFailure* failure) const;

    // Consumes the arena slots of an accepted transition and advances the chain to its child.
    DecisionStatus Commit(const Transition& transition, CvTacticalPosition* child, bool restart,
        const std::vector<int>& deaths, u32 commandIndex, DecisionFailure* failure);

    // Removes an attacker the forecast kills from the child's lists, returning true when it dies.
    bool TrackPredictedDeath(CvTacticalPosition* child, const STacticalAssignment& assignment) const;

    // Erases one unit from a child's available list through the friend hook.
    static void RemoveFromAvailable(CvTacticalPosition* child, int unitId);

    // Erases one unit from a child's not-quite-finished list through the friend hook.
    static void RemoveFromNotQuiteFinished(CvTacticalPosition* child, int unitId);

    // Answers whether the actor was already recorded as predicted dead.
    bool IsPredictedDead(const UnitRef& actor) const;

    // Returns one participant's start plot, or -1 for a unit outside the participant set.
    i32 StartPlot(int unitId) const;

    // Builds the move transition through the native move scorer.
    DecisionStatus BuildMove(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Builds the swap transition as the native coupled pair.
    DecisionStatus BuildSwap(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Builds the melee attack transition through the native melee scorer.
    DecisionStatus BuildMeleeAttack(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Builds the ranged attack transition through the native ranged scorer.
    DecisionStatus BuildRangedAttack(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Builds an air strike transition through the native air strike scorer, for an aircraft
    // group's leader.
    DecisionStatus BuildAirStrike(const PolicyCommand& command, u32 commandIndex, const SUnitStats& stats,
        const CvUnit& unit, Transition* transition, DecisionFailure* failure);

    // Builds an air sweep transition through the native air sweep scorer, for an aircraft group's
    // leader over the plot native picks for the interceptor that covers it, or for the units it would hit
    // without one.
    DecisionStatus BuildAirSweep(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Builds the pillage transition at the actor's current speculative plot.
    DecisionStatus BuildPillage(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Scores a final plot and copies the native closing row out of the scorer's scratch slot.
    DecisionStatus ScoreFinish(const SUnitStats& stats, u32 commandIndex, STacticalAssignment* row,
        DecisionFailure* failure, const std::vector<int>* patrols = nullptr);

    // Builds the explicit finish transition for a unit with movement left.
    DecisionStatus BuildFinish(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Rejects a finish or patrol for a unit that an earlier command already closed.
    DecisionStatus CheckNotClosed(const PolicyCommand& command, u32 commandIndex, DecisionFailure* failure) const;

    // Builds the patrol transition for a fighter that leads its group and can patrol at its base.
    DecisionStatus BuildPatrol(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure);

    // Collects the candidate commands for one participant at the current position.
    void CandidateCommands(const CvUnit* unit, std::vector<PolicyCommand>* candidates);
    // Appends one participant's legal commands, trying each candidate with a removed trial child.
    // The caller has refreshed the position's reach and opened a trial sweep scope.
    DecisionStatus AppendLegalCommands(const CvUnit* unit, std::vector<PolicyCommand>* commands, u32 commandIndex,
        DecisionFailure* failure, const LegalTrial* observe = nullptr);
    // Collects the melee attack, ranged attack, pillage, and patrol candidates of one available
    // participant, which all act from its current plot.
    void ActionCandidates(const SUnitStats& stats, PolicyCommand command, std::vector<PolicyCommand>* candidates);

    // The staged session context the adapter resolves facades through.
    PolicyContext& context_;
    // The admitted participant facades in request order.
    const std::vector<const CvUnit*>& participants_;
    // The command families the runtime caller allows.
    u32 supportedFamilies_;
    // The current chain position.
    CvTacticalPosition* position_;
    // The engagement target.
    CvPlot* target_;
    // The caller's movement reserve.
    i32 saveMovement_;
    // Whether finalized units must stand on their start plots.
    bool returnToStart_;
    // Each participant's start plot, in participant order.
    std::vector<i32> startPlots_;
    // The assignments accepted commands produced, in production order.
    std::vector<STacticalAssignment> produced_;
    // Where each command's produced assignments begin in the production order.
    std::vector<size_t> commandProducedFirst_;
    // Actors the forecast predicts dead, in first-death order.
    std::vector<UnitRef> deadActors_;
    // Actors an explicit finish command finalized.
    std::vector<UnitRef> finishedActors_;
    // Aircraft a group leader's finish stood down with it.
    std::vector<UnitRef> groupStoodDown_;
    // Holds alone leave the bound board valid for exact route checks.
    bool useRootRoutes_ = true;
    // True after a transition appended an A_RESTART marker.
    bool restartPending_ = false;
    // Unit ids of participants handed back to native, which no legal command names.
    std::set<int> handedBack_;
    // The session's exact-route results and gate for moves from the root.
    RootMoveChecks& rootMoveChecks_;
    const STacticalMovementGate* movement_;
};
