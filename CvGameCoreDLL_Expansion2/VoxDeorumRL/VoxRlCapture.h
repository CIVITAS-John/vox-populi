// Installed from simulator/capture/VoxRlCapture.h. Edit that source, then reinstall.

// Vox Deorum: recording capture manager. Owns capture lifecycle, segment
// state, dirty sets, and publication for the recording tree described in
// plans/stage-1/8-capture.md. Every entry point is called only after the
// caller has checked MOD_IPC_CHANNEL and gVoxRlCaptureEnabled. Hooks skip
// recording when no segment is armed.
#ifndef VOX_RL_CAPTURE_H
#define VOX_RL_CAPTURE_H

#include "VoxDeorumRL/schema/VoxRlFrame.h"
#include "VoxDeorumRL/schema/VoxRlSchema.generated.h"
#include "VoxDeorumRL/schema/VoxRlBlockStorage.h"
#include "VoxDeorumRL/schema/SearchIntent.h"
#include "VoxDeorumRL/VoxRlCaptureFiles.h"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

class CvCity;
class CvDangerPlots;
class CvPlot;
class CvTeam;
class CvUnit;
class CvAIOperation;
struct VoxRlRequestData;
struct VoxRlBlockIdentity;
struct STacticalAssignment;

// Cached at DLL load so disabled capture skips hooks before accessing the manager.
extern const bool gVoxRlCaptureEnabled;
// Vox Deorum: enables attack breakdowns for the first participant of recorded searches.
extern const bool gVoxRlDangerTraceEnabled;
// Vox Deorum: enables live border diagnostics for recorded players' moves.
extern const bool gVoxRlBorderTraceEnabled;

// Vox Deorum: labels moves during a march or native Gather, including those outside a search.
class VoxRlBorderTraceCommandScope
{
public:
	// Sets the current command for this player on the game core thread.
	VoxRlBorderTraceCommandScope(bool enabled, PlayerTypes player, const char* command);
	// Restores the surrounding command.
	~VoxRlBorderTraceCommandScope();

private:
	bool m_active;
	PlayerTypes m_previousPlayer;
	const char* m_previousCommand;
};

// Vox Deorum: keeps one relocation's live inputs until the caller finishes the movement step.
class VoxRlBorderTraceStep
{
public:
	// Associates caller metadata with the exact unit and plot; UnitMove can join a path step.
	VoxRlBorderTraceStep(bool enabled, const CvUnit& unit, const CvPlot* to,
		int pathFlags = -1, int pathDone = -1, bool combatAdvance = false, int unitMoveAllowed = -1);
	// Writes the saved relocation when the step closes, using the remaining movement points.
	~VoxRlBorderTraceStep();
	// Records why UnitPathTo returned and any movement points saved before finishMoves.
	void NotePathExit(const char* reason, int movesLeft = -1);
	// Captures border inputs at the coordinate change and logs immediately if no step tracks the relocation.
	static void NoteRelocation(const CvUnit& unit, const CvPlot& from, const CvPlot& to, bool visibleBeforeMove);

private:
	const CvUnit* m_unit;
	const CvPlot* m_to;
	VoxRlBorderTraceStep* m_previous;
	int m_pathFlags;
	int m_pathDone;
	int m_unitMoveAllowed;
	const char* m_pathExit;
	int m_movesLeft;
	bool m_combatAdvance;
	std::string m_row;
};

// Vox Deorum: collects the first participant's native starting-plot query without repeating it.
class VoxRlStartingDangerTrace
{
public:
	// Matches one search participant and remembers the key used in the recording index.
	VoxRlStartingDangerTrace(const VoxRlBlockIdentity& identity, int attemptIndex, const CvUnit* unit);
	// Logs the total and individual contributions after the search.
	~VoxRlStartingDangerTrace();
	// Claims the first matching lookup, so recursive or later queries cannot replace it.
	static VoxRlStartingDangerTrace* Claim(PlayerTypes player, const CvUnit& unit, const CvPlot& plot);
	// Temporarily hides the search trace during a native danger refresh.
	static VoxRlStartingDangerTrace* Suspend();
	// Restores the trace after the native danger refresh.
	static void Restore(VoxRlStartingDangerTrace* trace);
	// Records the total returned to the search before its scoring adjustments.
	void SetTotal(int damage);
	// Records one unit attack, or a capture that makes the plot unsafe.
	void AddUnit(const CvUnit& unit, int damage);
	// Records one city attack.
	void AddCity(const CvCity& city, int damage);
	// Converts incoming city damage to the shares charged to a surviving garrison.
	void ScaleGarrisonShares(int unitMaxHitPoints, int cityMaxHitPoints);

private:
	struct Hit
	{
		int owner;
		int unit;
		int city;
		int plot;
		int damage;
	};
	const VoxRlBlockIdentity& m_identity;
	int m_attemptIndex;
	int m_unit;
	int m_plot;
	int m_total;
	bool m_claimed;
	std::vector<Hit> m_hits;
	VoxRlStartingDangerTrace* m_previous;
	// Each trace owns its place in the active search scope and cannot be copied.
	VoxRlStartingDangerTrace(const VoxRlStartingDangerTrace&);
	VoxRlStartingDangerTrace& operator=(const VoxRlStartingDangerTrace&);
};

// Vox Deorum: tracks nested setXY calls while capture is enabled.
class VoxRlUnitMoveScope
{
public:
	// Enters a move on the game core thread.
	explicit VoxRlUnitMoveScope(bool enabled);
	// Leaves the move on every exit path.
	~VoxRlUnitMoveScope();
	// Says whether a game core move is still in progress.
	static bool IsMoving();

private:
	bool m_tracking;
	// Each move depth entry must leave exactly once.
	VoxRlUnitMoveScope(const VoxRlUnitMoveScope&);
	VoxRlUnitMoveScope& operator=(const VoxRlUnitMoveScope&);
};

// Request caller types recorded in request headers and result metadata.
enum
{
	VOX_RL_CALLER_FULL = 0,
	VOX_RL_CALLER_OPPORTUNITY = 1
};

// Retry outcomes describing what the previous attempt of the same engagement
// produced. First attempts carry VOX_RL_RETRY_FIRST.
enum
{
	VOX_RL_RETRY_FIRST = 0,
	VOX_RL_RETRY_PREVIOUS_EMPTY = 1,
	VOX_RL_RETRY_PREVIOUS_EXECUTION_FAILED = 2
};

// Visibility bitset kinds for flip records.
enum
{
	VOX_RL_BITSET_REVEALED = 0,
	VOX_RL_BITSET_VISIBLE = 1,
	VOX_RL_BITSET_KNOWN_VISIBLE = 2,
	VOX_RL_BITSET_INVISIBLE_VISIBLE = 3
};

// One owner-qualified board identity used by the dirty sets.
struct VoxRlEntityKey
{
	int owner;
	int id;
	VoxRlEntityKey() : owner(-1), id(-1) {}
	VoxRlEntityKey(int iOwner, int iId) : owner(iOwner), id(iId) {}
	bool operator<(const VoxRlEntityKey& other) const
	{
		if (owner != other.owner) return owner < other.owner;
		return id < other.id;
	}
};

// One visibility flip candidate. The dirty set keeps the latest value for
// each team, plot, and bitset kind.
struct VoxRlVisibilityKey
{
	int team;
	int plotIndex;
	int kind;
	VoxRlVisibilityKey() : team(-1), plotIndex(-1), kind(-1) {}
	VoxRlVisibilityKey(int iTeam, int iPlot, int iKind) : team(iTeam), plotIndex(iPlot), kind(iKind) {}
	bool operator<(const VoxRlVisibilityKey& other) const
	{
		if (team != other.team) return team < other.team;
		if (plotIndex != other.plotIndex) return plotIndex < other.plotIndex;
		return kind < other.kind;
	}
};

// One grouped visibility word: the team, kind, and thirty-two-plot word position.
struct VoxRlVisibilityWordKey
{
	int team;
	int kind;
	int wordIndex;
	VoxRlVisibilityWordKey() : team(-1), kind(-1), wordIndex(-1) {}
	VoxRlVisibilityWordKey(int iTeam, int iKind, int iWord) : team(iTeam), kind(iKind), wordIndex(iWord) {}
	bool operator<(const VoxRlVisibilityWordKey& other) const
	{
		if (team != other.team) return team < other.team;
		if (kind != other.kind) return kind < other.kind;
		return wordIndex < other.wordIndex;
	}
};

// One grouped visibility word's accumulated payload: the changed bits and their values.
struct VoxRlVisibilityWordValue
{
	unsigned int mask;
	unsigned int bits;
	VoxRlVisibilityWordValue() : mask(0), bits(0) {}
};

// One published or pending frame in a segment stream.
struct VoxRlFrameEntry
{
	unsigned __int64 offset;
	unsigned int length;
	int blockKind;
	unsigned int requestSequence;
	unsigned int decisionId;
	int attemptIndex;
	VoxRlFrameEntry() : offset(0), length(0), blockKind(0), requestSequence(0), decisionId(0), attemptIndex(-1) {}
};

// Filters and paths resolve once per enabled VD game attachment. The enable
// flag is cached at DLL load and defaults to off.
struct VoxRlCaptureConfig
{
	bool enabled;
	std::string rootOverride;    // VOX_RL_CAPTURE_ROOT
	bool filterPlayers;
	std::set<int> players;       // VOX_RL_CAPTURE_PLAYERS
	bool timings;                // VOX_RL_CAPTURE_TIMINGS
	VoxRlCaptureConfig();
};

// The recording capture manager. One instance per process; all work happens
// on the game core thread.
class VoxRlCapture
{
public:
	static VoxRlCapture& GetInstance();

	// Identity discovery uses the existing save-data table through the
	// connection service's Lua state. Returns false while the game UUID has
	// not been established yet.
	bool DiscoverGameUuid();

	// Lifecycle hooks.
	void OnGameStartOrLoad();
	void Shutdown();
	// Finalizes the recording at the victory announcement: commits the
	// open segment, releases the output handles, and ignores capture
	// hooks until a new game starts. The victory archive can then move
	// the recording directory.
	void OnGameConcluded();

	// Checkpoint hooks.
	void OnPreDangerCheckpoint(PlayerTypes ePlayer);
	// Closes the actor's recording after unit reset and turn-end cleanup.
	void OnTurnComplete(PlayerTypes ePlayer);
	void OnCampaignSeam(PlayerTypes ePlayer);
	// Selects the native military phase for later request and event rows.
	// This accepts every actor so out-of-turn events keep their actual context.
	void SetMilitaryPhase(PlayerTypes ePlayer, int phase);
	// Records the selected operation batch after UpdateOperations returns.
	void OnOperationSelectionComplete(PlayerTypes ePlayer);
	// Reconciles operation and board changes before tactical work consumes them.
	void OnPreTacticalReconciliation(PlayerTypes ePlayer);
	// Records one completed operation invocation before the next operation runs.
	void OnOperationInvocationComplete(PlayerTypes ePlayer, int operationId, int result);
	// Emits the completed operation movement batch, including an empty batch.
	void OnOperationalMovesComplete(PlayerTypes ePlayer);
	// Binds the observation immediately before native posture selection.
	void OnStanceAssessmentReady(PlayerTypes ePlayer);
	// Retains the post-priority stance labels for the bound assessment.
	void OnStanceChoicesReady(PlayerTypes ePlayer);
	// Flushes the first zone dispatch and emits its stance batch once.
	void OnFirstZoneDispatch(PlayerTypes ePlayer);
	// Emits the completed zone reinforcement batch, including an empty batch.
	void OnZoneReinforcementComplete(PlayerTypes ePlayer);
	// Retains one worker that native walked toward a build directive.
	void NoteWorkerAssignment(PlayerTypes ePlayer, const CvUnit* pUnit, int plotIndex, int buildType,
		int directiveType, int source, int sentryKind, int sentryWeight);
	// Emits one homeland pass's worker assignments when any were retained.
	void OnWorkerMovesComplete(PlayerTypes ePlayer);

	// Nested operation causes restore the enclosing owner-qualified context.
	void PushOperationChangeCause(PlayerTypes eOwner, PlayerTypes eInitiatingPlayer, int cause,
		int operationId = -1);
	void PopOperationChangeCause();
	// Marks operation state changed under the current owner-qualified cause.
	void NoteOperationChanged(PlayerTypes eOwner, int operationId);
	// Records one operation only after native initialization accepts it.
	void NoteOperationCreated(PlayerTypes eOwner, int operationId);
	// Saves the final operation state and removal reason before deletion.
	void NoteOperationRemoved(PlayerTypes eOwner, int operationId, int abortReason);
	// Retains one accepted focus-area addition or center-based removal.
	void NoteFocusAreaChanged(PlayerTypes eOwner, int kind, int centerPlotIndex,
		int radius, int expiryTurn);

	// Snapshot a live policy boundary without claiming a native search or result.
	bool CapturePolicyBoundary(PlayerTypes player, unsigned int& world, unsigned int& sequence);
	// Opens a decision for this caller unless one is already active.
	void BeginEngagement(int callerType, PlayerTypes ePlayer);
	// Ends the decision and clears its staged command and trace identity.
	void EndEngagement();
	void NoteExecutionResult(bool bSuccess);
	// Stages the command kind and Gather's prepared army limits for the next search attempt.
	// Pass an empty unit list for None or Withdraw.
	void SetSearchCommandRules(VoxRlSearchCommandKind kind,
		const std::vector<RequestCommandUnitRecord>& units);
	// Wraps one native FindBestUnitAssignments call: builds the decision
	// request with pending changes and explicit purpose, invokes the native search once,
	// and snapshots the result. The native search itself is unchanged.
	std::vector<STacticalAssignment> SearchAssignments(int callerType, SearchIntent eSearchIntent, PlayerTypes ePlayer,
		const std::vector<CvUnit*>& vUnits, CvPlot* pTarget, int eAggression,
		std::set<int>& unuseableUnits, bool bTargetDistanceRelevant,
		bool bReturnToStartPositions, int iSaveMovement, const STacticalFlavors& flavors);

	// Danger lifecycle hooks.
	void OnDangerRefreshBegin(const CvDangerPlots& danger);
	void OnDangerRefreshComplete(const CvDangerPlots& danger);
	bool OnDangerDiscoveryBegin(const CvDangerPlots& danger, const CvUnit* pUnit);
	void OnDangerDiscoveryEnd(const CvDangerPlots& danger);
	void NoteDangerDirty(PlayerTypes eObserver);

	// Dirty notifications from audited setters. They only mark keys; safe
	// boundaries collect complete records after the mutation finishes.
	void NoteUnitChanged(PlayerTypes eOwner, int iUnitId);
	void NoteUnitPromotionsChanged(PlayerTypes eOwner, int iUnitId);
	void NoteUnitCreated(PlayerTypes eOwner, int iUnitId, int creationReason,
		const CvUnit* pSourceUnit);
	void NoteUnitRemoved(PlayerTypes eOwner, int iUnitId);
	void NoteCityChanged(PlayerTypes eOwner, int iCityId);
	void NoteCityCreated(PlayerTypes eOwner, int iCityId);
	void NoteCityRemoved(PlayerTypes eOwner, int iCityId);
	void NotePlotChanged(int iPlotIndex);
	void NoteVisibilityChanged(TeamTypes eTeam, int iPlotIndex, int iBitsetKind, bool bValue);
	// Records one team's known-visibility reset: the reader clears that team's
	// complete known-visible bitset before the same request's ordinary flips.
	void NoteKnownVisibilityReset(TeamTypes eTeam);
	// Marks the captured zone snapshot dirty after a native dominance zone
	// rebuild; the next collection compares and re-accepts the table.
	void NoteTacticalZonesRebuilt();
	// Marks the captured team passability table dirty after a technology
	// ownership change; the next collection recollects the small team table.
	void NoteTeamTechsChanged();
	void NoteRevealedOverrideChanged(TeamTypes eTeam, int iPlotIndex, bool bRemoved);
	void NoteInterceptorCacheChanged(PlayerTypes ePlayer);
	void NoteTeamRelationChanged(TeamTypes eTeam, TeamTypes eOtherTeam);
	void NoteWarStateChanged(TeamTypes eTeam, TeamTypes eOtherTeam);
	void NoteUnitAttackCountChanged(PlayerTypes eOwner, int iUnitId);
	void NoteCityAttackCountChanged(PlayerTypes eOwner, int iCityId);
	void NotePlayerResistanceChanged(PlayerTypes ePlayer);
	// Refreshes this player's resource rows after its native used counter changes.
	void NotePlayerResourceChanged(PlayerTypes ePlayer);
	void NoteTopologyInvalidated();

	// True when a segment is armed for the given observer.
	bool IsObserving(PlayerTypes ePlayer) const;
	// True when resolved filters admit buffered military events for a player.
	bool AdmitsMilitaryEvents(PlayerTypes ePlayer) const;

private:
	friend class VoxRlBorderTraceStep;
	VoxRlCapture();
	~VoxRlCapture();
	VoxRlCapture(const VoxRlCapture&);
	VoxRlCapture& operator=(const VoxRlCapture&);

	struct Segment;
	class PendingRequest;
	struct Engagement;
	struct OperationCaptureState;
	struct PlayerMapCache;
	struct OperationCauseContext;

	// Per-attachment turn-scoped campaign reuse: one CAMPAIGN block serves
	// compatible same-turn WORLD replacements. The built bytes stay in
	// capture-level storage until the first segment that publishes writes
	// them, so a suppressed first segment leaves the block available for the
	// next same-turn segment.
	unsigned int m_campaignTurnPlayer;
	int m_campaignTurn;
	unsigned int m_campaignStaticGeneration;
	unsigned int m_campaignGeneration;
	unsigned int m_campaignAlignedWorldGeneration;
	unsigned int m_campaignAlignedNextDeltaSequence;
	std::string m_campaignRelPath;
	unsigned int m_campaignFramedLength;
	VoxRlOwnedBlockStorage m_campaignStorage;

	// Open segment streams and index. The stream, the index, and the
	// segment directory itself are created only when the segment publishes;
	// pending frames wait in bounded memory.
	VoxRlOutputFile m_segmentStream;
	VoxRlOutputFile m_segmentIndex;
	unsigned __int64 m_segmentStreamBytes;

	// Resolves configuration and the capture root once per attachment.
	bool ResolveConfiguration();
	bool ResolveCaptureRoot();
	bool AdmitsPlayer(PlayerTypes ePlayer) const;
	// Reserves the next free generation number for a baseline file,
	// counting from one within the target directory and prefix.
	unsigned int ReserveGeneration(const std::string& directory, const char* prefix);

	// Segment lifecycle helpers.
	void CloseSegment(const char* closureReason);
	// Counts unresolved replacements when a player turn closes and logs the running totals.
	void ClosePlayerTurn(const char* closureReason);
	// Reports the counters at game end.
	void LogWorldReplacementTotals() const;
	void FailSegment(const char* closureReason);
	void StartSegment(PlayerTypes ePlayer, int iTurn, bool worldReplacement = false);
	// Reports whether the current pre-Campaign segment holds the actor turn's
	// stance assessment bound to its WORLD.
	bool HoldsPreCampaignAssessment(PlayerTypes ePlayer, int iTurn,
		unsigned int worldGeneration) const;
	// Opens a pending WORLD at a safe native danger refresh, Campaign start, or eligible search.
	bool ReplacePendingWorld(const char* omissionStage);
	bool BuildAndWriteStatic();
	// Captures the checkpoint WORLD in segment-owned memory so it can be
	// published only after the compatible CAMPAIGN exists.
	bool BuildWorldBaseline(PlayerTypes ePlayer, int iTurn);
	// Writes the checkpoint WORLD retained by BuildWorldBaseline.
	bool WriteWorldBaseline();
	// Builds the CAMPAIGN block into capture-level storage and binds this
	// segment to it. The file write happens at publication.
	bool BuildAndBindCampaign(PlayerTypes ePlayer, int iTurn,
		unsigned int alignedWorldGeneration, unsigned int alignedNextDeltaSequence);
	// Writes the capture-level CAMPAIGN bytes to their reserved path.
	bool WriteCampaignBaseline();
	// Appends one suppressed-segment line to suppressed.jsonl at the
	// recording root, carrying the omissions that would otherwise never
	// reach disk.
	void AppendSuppressedLine(const char* closureReason);
	// Publishes the segment when a compatible CAMPAIGN is bound and a
	// decision request has been enqueued. The budget overflow path may pass
	// allowWithoutDecision to flush a large synchronization-only backlog
	// instead of failing the segment.
	void PublishPendingFrames(bool allowWithoutDecision = false);
	bool AppendIndexLine(const char* line);
	void AddCoverageOmission(const char* reason);
	// Writes one segment's accumulated timing summary to VoxRlCapture.csv when
	// the opt-in timing configuration is active. failed marks a failed segment.
	void WriteTimingSummary(const char* closureReason, bool failed);
	// Publishes every frame appended since the previous commit as one
	// batch. A closure-only batch commits without new binary frames.
	void CommitBatch(bool closureOnly, const char* closureReason);
	// Collects pending changes; successful publication clears the dirty sets.
	bool CollectDelta(VoxRlRequestData& data);
	void ClearDirtyState();
	// Consumes relation snapshots accepted by the last enqueued request.
	void CommitBufferedRelations();
	// Consumes operation, boundary, stance, and focus rows accepted by a request.
	void CommitOperationalRows();
	// Appends one finished block to the segment's pending frames or stream
	// and records its frame index entry.
	bool EnqueueFrame(const void* bytes, unsigned int length, int blockKind,
		unsigned int requestSequence, unsigned int decisionId, int attemptIndex);
	// Emits one staged request block and consumes its sequence.
	bool EmitStagedRequest();
	// Emits one synchronization request from all pending producer state.
	bool EmitSynchronizationRequest();
	// Builds the block identity of the segment's next request.
	VoxRlBlockIdentity RequestIdentity(unsigned int decisionId) const;
	// Commits the producer state that an enqueued request carried.
	void AcceptRequest();
	// Queues one campaign boundary row for the player's next request.
	void QueueCampaignBoundary(PlayerTypes ePlayer, int kind, unsigned int worldGeneration,
		unsigned int deltaSequence);
	// Builds one REQUEST block from staged rows, enqueues it, and commits the
	// accepted producer state shared by both emitters. recordTimings selects
	// the staged path's build timing and request counters.
	bool EnqueueRequestBlock(VoxRlRequestData& data, const char* buildFailureReason, bool recordTimings);
	// Initializes common request header context and consumes one actor-turn order.
	void InitializeRequestHeader(VoxRlRequestData& data);
	// Finds the nearest active cause for one owner, optionally requiring an operation identity.
	const OperationCauseContext* FindOperationCause(PlayerTypes eOwner, bool requireOperationId) const;
	// Compares live operations with the last accepted owner inventory and queues versions.
	bool ReconcileOperations(PlayerTypes eOwner, int recordKind, int invocationResult,
		int operationId = -1);
	// Records an accepted operation mutation, optionally admitting a new identity.
	void NoteOperationChangedInternal(PlayerTypes eOwner, int operationId, bool allowNew);
	// Invokes the unmodified native search once for every caller path.
	std::vector<STacticalAssignment> RunNativeSearch(const std::vector<CvUnit*>& vUnits,
		class CvPlot* pTarget, int eAggression, std::set<int>& unuseableUnits,
		bool bTargetDistanceRelevant, bool bReturnToStartPositions, int iSaveMovement,
		const STacticalFlavors& flavors, SearchIntent eSearchIntent);
	// Builds and closes a purpose-labeled decision request/result pair around
	// one native search invocation.
	void RunCapturedSearch(int callerType, SearchIntent eSearchIntent, PlayerTypes ePlayer,
		const std::vector<CvUnit*>& vUnits, CvPlot* pTarget, int eAggression,
		std::set<int>& unuseableUnits, bool bTargetDistanceRelevant,
		bool bReturnToStartPositions, int iSaveMovement, const STacticalFlavors& flavors,
		std::vector<STacticalAssignment>& results);
	// Resolves a unit's owner-qualified iteration index, assigning a new
	// one for units created after the WORLD build.
	unsigned int UnitIterationIndex(PlayerTypes eOwner, int iUnitId);
	unsigned int CityIterationIndex(PlayerTypes eOwner, int iCityId);
	// Seeds delta iteration indices from the exact unit and city order used
	// by the WORLD block.
	void SeedWorldIterationIndices();

	// Formats an unsigned 64-bit value as exact decimal text for the index.
	static std::string NumberText(unsigned __int64 value);

	VoxRlCaptureConfig m_config;
	bool m_configResolved;
	bool m_rootResolved;
	std::string m_captureRoot;      // .../VoxDeorumRL
	std::string m_gameDirectory;    // <root>/<game-id>
	VoxRlGameUuid m_gameUuid;
	bool m_gameUuidKnown;
	char m_gameUuidText[40];
	unsigned int m_staticGeneration;
	bool m_staticGenerationWritten;
	std::string m_staticRelPath;
	unsigned int m_staticFramedLength;
	bool m_topologyInvalidated;
	// Holds the player maps written into the current STATIC and each player's latest map.
	PlayerMapCache* m_playerMaps;
	// A war change marks the next pre-refresh moment as a WORLD
	// replacement checkpoint.
	bool m_worldReplacementPending;
	unsigned int m_turnsWithPendingWorldReplacement;
	unsigned int m_searchesSkippedForPendingWorldReplacement;
	unsigned int m_decisionIdCounter;
	bool m_identityPendingLogged;
	// Pending STATIC construction time and bytes accrued since the previous
	// timing summary; folded into the next segment summary.
	unsigned __int64 m_staticConstructNs;
	unsigned __int64 m_staticWriteFlushNs;
	unsigned __int64 m_staticBuildBytes;
	// True when the native tactical zone table was rebuilt since the last
	// accepted snapshot; collection compares and re-accepts when set.
	bool m_zoneSnapshotDirty;
	// True when technology ownership changed since the last collected team
	// passability table.
	bool m_teamPassabilityDirty;
	Segment* m_segment;
	Engagement* m_engagement;
	OperationCaptureState* m_operationState;
	// Refreshes the cached maps of one player and its living teammates from native state.
	void RefreshTeamPlayerMaps(PlayerTypes ePlayer);
	std::vector<OperationCauseContext>* m_operationCauseStack;
	// Nested danger refreshes belong to the active search request.
	bool m_searchActive;
	// Native getters may refresh danger while WORLD or REQUEST rows are collected.
	bool m_collectingState;
	bool m_shuttingDown;
	bool m_concluded;
};

// Restores an enclosing operation cause automatically on every return path. The scope also
// tracks the running operation when capture is off, so tactical flavors can find the same
// operation that a captured request names.
class VoxRlOperationCaptureScope
{
public:
	VoxRlOperationCaptureScope(bool enabled, PlayerTypes eOwner,
		PlayerTypes eInitiatingPlayer, int cause, int operationId = -1);
	~VoxRlOperationCaptureScope();
private:
	bool m_enabled;
	bool m_tracked;
	VoxRlOperationCaptureScope(const VoxRlOperationCaptureScope&);
	VoxRlOperationCaptureScope& operator=(const VoxRlOperationCaptureScope&);
};

// Returns the innermost operation the owner is running inside an operation scope, or -1.
// Mirrors the request header's operation, and works whether or not capture is on.
int VoxRlCurrentOperationId(PlayerTypes eOwner);

#endif
