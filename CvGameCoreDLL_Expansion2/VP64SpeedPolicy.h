// VP64SpeedPolicy.h: the policy choice's unit sanity values, once per decision, for the 64-bit out-of-process build.
// Included at the end of CvPolicyAI.h; without VP64_SPEED_POLICY its two macros expand to the original code, so the
// DLL built without the define is the DLL without this package.
//
// CvPolicyAI::WeightPolicyAttributes asks the capital's CheckUnitBuildSanity(eUnit, false, 10, true, true) for every
// unit class the player has a unit for, once for every policy and branch it weighs, although the answer depends on the
// player and the unit only. With VP64_SPEED_POLICY, one decision (one CvPolicyAI::ChooseNextPolicy call) keeps the
// answer per unit: the first ask of a unit in the decision runs the original call at the original moment (the first
// policy weighed asks every unit, in the original order, so every lazy update the sanity check runs - the player's
// found values with the settler evaluator's flavour multipliers, the tactical analysis map's refresh - runs exactly as
// before); every later ask of that unit in the decision returns the kept answer. Nothing in a decision changes the
// game state between two asks (it weighs, sorts and logs; the choice is adopted by the caller after it returns).
// Not lazier on purpose: asking only for the units a policy reads (faith purchase, the unit's own policy) would skip
// the first policy's calls and with them those lazy updates, which then run later, from another game state.
//
// Defines: VP64_SPEED_POLICY (the kept answers); VP64_SPEED_POLICY_VERIFY (every kept answer is asked again from the
// original call, compared and logged through VP64SpeedVerify.h, package POLICY, and the fresh answer is played);
// VP64_SPEED_POLICY_SPOIL=<n> and VP64_SPEED_POLICY_SPOIL_EVERY=<n> (the negative controls: the n-th, or every n-th,
// kept answer stored wrong by 1000).
//
// Threads: the decision is per thread (thread_local); an ask on a thread without a decision of the same player (a Lua
// ScorePolicy from the interface, any other caller) runs the original call.
#pragma once
#ifndef VP64_SPEED_POLICY_H
#define VP64_SPEED_POLICY_H

#if defined(VP64_SPEED_PO1)
// PO1 (VP64_SPEED_PO1, which needs VP64_SPEED_POLICY): the same decision also keeps the player's
// CountAllImprovement, CountAllResource, CountAllPlotType, CountAllFeature and CountAllTerrain answers per info.
// CvPolicyAI::WeightPolicyAttributes asks every one of them for every info type, for every policy it weighs, but the
// answers depend on the player's cities and their plots only (CvCity::Count* walk the city's plots and read the plot's
// feature, improvement, plot type, resource, terrain and, for resources, whether the city can work it). Nothing in a
// decision writes any of that (it weighs, sorts and logs; the lazy updates of the sanity checks write found values and
// the tactical map), so the first ask of a (kind, info) in the decision runs the original count and every later ask
// returns the kept one. The counts have no side effects, so keeping them changes no order of anything.
// Defines: VP64_SPEED_PO1_VERIFY (every later ask is counted again by the original, compared and logged through
// VP64SpeedVerify.h, package PO1, and the fresh count is played; stores = original counts made, checks = asks the
// fast path answers from the kept count); VP64_SPEED_PO1_SPOIL=<n> (with _VERIFY: at the n-th reuse, row PO1.reuse,
// the kept count turns 1000 too high for the rest of its decision, which the compare must catch) and
// VP64_SPEED_PO1_SPOIL_EVERY=<n> (without _VERIFY: every n-th kept count stored 1000 too high, a game that must change).
// Threads: the counts live in the decision's DecisionScope (thread_local, per player); an ask on a thread without a
// decision of the same player runs the original count.
#  if !defined(VP64_SPEED_POLICY)
#    error VP64_SPEED_PO1 keeps its counts in VP64_SPEED_POLICY's decision scope: define both
#  endif
#endif
#line 27
#if defined(VP64_SPEED_POLICY)

class CvPlayer;

namespace VP64Policy
{
#if defined(VP64_SPEED_PO1)
	// PO1: the kinds of CvPlayer::CountAll* answer a decision keeps
	enum CountKind { kCountImprovement, kCountResource, kCountPlotType, kCountFeature, kCountTerrain, kNumCountKinds };
#endif
#line 33
	// one policy decision of one player on this thread; scopes nest (the inner one has its own answers)
	class DecisionScope
	{
	public:
		explicit DecisionScope(const CvPlayer* pPlayer);
		~DecisionScope();
		int m_ePlayer;
		std::vector<int> m_aiSanity;   // per UnitTypes, kUnknown until asked
		DecisionScope* m_pOuter;
#if defined(VP64_SPEED_PO1)
		std::vector<int> m_aiCounts[kNumCountKinds];   // PO1: per kind, per info, -1 until asked
#endif
#line 42
	private:
		DecisionScope(const DecisionScope&);
		DecisionScope& operator=(const DecisionScope&);
	};

	// the capital's CheckUnitBuildSanity(eUnit, false, 10, true, true), kept for the current decision
	int UnitSanity(CvPlayer* pPlayer, UnitTypes eUnit);
#if defined(VP64_SPEED_PO1)
	// PO1: the player's CountAllImprovement/Resource/PlotType/Feature/Terrain(iInfo), kept for the current decision
	int CountAll(CvPlayer* pPlayer, CountKind eKind, int iInfo);
#endif
#line 49
}

#define VP64_POLICY_DECISION_SCOPE(pPlayer) VP64Policy::DecisionScope vp64PolicyDecision(pPlayer);
#define VP64_POLICY_UNIT_SANITY(pPlayer, eUnit) VP64Policy::UnitSanity(pPlayer, eUnit)

#else

#define VP64_POLICY_DECISION_SCOPE(pPlayer)
#define VP64_POLICY_UNIT_SANITY(pPlayer, eUnit) pPlayer->getCapitalCity()->GetCityStrategyAI()->GetUnitProductionAI()->CheckUnitBuildSanity(eUnit, false, 10, true, true)

#endif

#endif // VP64_SPEED_POLICY_H
