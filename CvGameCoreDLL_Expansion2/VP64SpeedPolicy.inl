// VP64SpeedPolicy.inl: the implementation of VP64SpeedPolicy.h. Included once, at the end of CvPolicyAI.cpp, only
// with VP64_SPEED_POLICY.
#if defined(VP64_SPEED_POLICY_VERIFY) || defined(VP64_SPEED_POLICY_SPOIL) || defined(VP64_SPEED_POLICY_SPOIL_EVERY)
#include "VP64SpeedVerify.h"
#endif
#include <climits>

namespace VP64Policy
{
namespace
{
	const int kUnknown = INT_MIN;   // CheckUnitBuildSanity returns an SR_ code (0 to -6) or a weight >= 1
#if defined(_WIN64)
	thread_local DecisionScope* t_pDecision = NULL;
#else
	// Vox Deorum: VC9 supports constant-initialized TLS pointers.
	__declspec(thread) DecisionScope* t_pDecision = NULL;
#endif

	inline int OriginalSanity(CvPlayer* pPlayer, UnitTypes eUnit)
	{
		return pPlayer->getCapitalCity()->GetCityStrategyAI()->GetUnitProductionAI()->CheckUnitBuildSanity(eUnit, false, 10, true, true);
	}
}

DecisionScope::DecisionScope(const CvPlayer* pPlayer)
	: m_ePlayer(pPlayer ? (int)pPlayer->GetID() : (int)NO_PLAYER)
	, m_pOuter(t_pDecision)
{
	t_pDecision = this;
}

DecisionScope::~DecisionScope()
{
	t_pDecision = m_pOuter;
}

int UnitSanity(CvPlayer* pPlayer, UnitTypes eUnit)
{
	DecisionScope* pDecision = t_pDecision;
	const int iNumUnits = GC.getNumUnitInfos();
	if (pDecision == NULL || pDecision->m_ePlayer != (int)pPlayer->GetID() || eUnit < 0 || (int)eUnit >= iNumUnits)
		return OriginalSanity(pPlayer, eUnit);

	if (pDecision->m_aiSanity.empty())
		pDecision->m_aiSanity.assign(iNumUnits, kUnknown);

	int& iKept = pDecision->m_aiSanity[eUnit];
	if (iKept == kUnknown)
	{
		// the first ask of this unit in the decision: the original call, at the original moment
		const int iValue = OriginalSanity(pPlayer, eUnit);
		iKept = iValue;
#if defined(VP64_SPEED_POLICY_SPOIL)
		if (VP64_SPEED_SPOIL_NOW("POLICY", VP64_SPEED_POLICY_SPOIL))
			iKept += 1000;   // wrong enough to reach a choice (the readers cap at 150 and 225)
#elif defined(VP64_SPEED_POLICY_SPOIL_EVERY)
		if (VP64_SPEED_SPOIL_EVERY("POLICY", VP64_SPEED_POLICY_SPOIL_EVERY))
			iKept += 1000;   // wrong enough to reach a choice (the readers cap at 150 and 225)
#elif defined(VP64_SPEED_POLICY_VERIFY)
		VP64_SPEED_SPOIL_NOW("POLICY", 0);   // counts the store (stores = original calls made)
#endif
		return iValue;
	}

#if defined(VP64_SPEED_POLICY_VERIFY)
	// every later ask: the original call again, compared with the kept answer; the fresh answer is played
	const int iOrig = OriginalSanity(pPlayer, eUnit);
	VP64_SPEED_CHECK_K("POLICY", "CvPolicyAI::WeightPolicyAttributes", iKept, iOrig, pPlayer->GetID(), eUnit, 0, 0);
	return iOrig;
#else
	return iKept;
#endif
}
}
#if defined(VP64_SPEED_PO1)
// PO1: the policy choice's CvPlayer::CountAll* answers, once per decision (VP64SpeedPolicy.h)
#if defined(VP64_SPEED_PO1_SPOIL) && !defined(VP64_SPEED_PO1_VERIFY)
#error VP64_SPEED_PO1_SPOIL is the verify build's negative control: define VP64_SPEED_PO1_VERIFY too
#endif
#if defined(VP64_SPEED_PO1_VERIFY) || defined(VP64_SPEED_PO1_SPOIL) || defined(VP64_SPEED_PO1_SPOIL_EVERY)
#include "VP64SpeedVerify.h"
#endif
namespace VP64Policy
{
namespace
{
	const int kCountUnknown = -1;   // a count is >= 0

	inline int OriginalCount(CvPlayer* pPlayer, CountKind eKind, int iInfo)
	{
		switch (eKind)
		{
		case kCountImprovement:
			return pPlayer->CountAllImprovement((ImprovementTypes)iInfo);
		case kCountResource:
			return pPlayer->CountAllResource((ResourceTypes)iInfo);
		case kCountPlotType:
			return pPlayer->CountAllPlotType((PlotTypes)iInfo);
		case kCountFeature:
			return pPlayer->CountAllFeature((FeatureTypes)iInfo);
		default:
			return pPlayer->CountAllTerrain((TerrainTypes)iInfo);
		}
	}

	inline int NumInfos(CountKind eKind)
	{
		switch (eKind)
		{
		case kCountImprovement:
			return GC.getNumImprovementInfos();
		case kCountResource:
			return GC.getNumResourceInfos();
		case kCountPlotType:
			return GC.getNumPlotInfos();
		case kCountFeature:
			return GC.getNumFeatureInfos();
		default:
			return GC.getNumTerrainInfos();
		}
	}
}

int CountAll(CvPlayer* pPlayer, CountKind eKind, int iInfo)
{
	DecisionScope* pDecision = t_pDecision;
	const int iNumInfos = NumInfos(eKind);
	if (pDecision == NULL || pDecision->m_ePlayer != (int)pPlayer->GetID() || (int)eKind < 0 ||
		(int)eKind >= (int)kNumCountKinds || iInfo < 0 || iInfo >= iNumInfos)
		return OriginalCount(pPlayer, eKind, iInfo);

	std::vector<int>& aiKept = pDecision->m_aiCounts[eKind];
	if (aiKept.empty())
		aiKept.assign(iNumInfos, kCountUnknown);

	int& iKept = aiKept[iInfo];
	if (iKept == kCountUnknown)
	{
		// the first ask of this (kind, info) in the decision: the original count
		const int iValue = OriginalCount(pPlayer, eKind, iInfo);
		iKept = iValue;
#if defined(VP64_SPEED_PO1_VERIFY)
		VP64_SPEED_SPOIL_NOW("PO1", 0);   // counts the store (stores = original counts made)
#elif defined(VP64_SPEED_PO1_SPOIL_EVERY)
		if (VP64_SPEED_SPOIL_EVERY("PO1", VP64_SPEED_PO1_SPOIL_EVERY))
			iKept += 1000;   // wrong enough to reach a choice (a count multiplies a policy's per-plot yields)
#endif
		return iValue;
	}

#if defined(VP64_SPEED_PO1_VERIFY)
	// every later ask: the original count again, compared with the kept one; the fresh count is played
	const int iOrig = OriginalCount(pPlayer, eKind, iInfo);
#  if defined(VP64_SPEED_PO1_SPOIL)
	// the verify build's negative control: at the n-th reuse (row PO1.reuse) the kept count turns 1000 too high and
	// stays so for the rest of the decision; the compare must show it (a store is spoiled at a reuse, not at its store,
	// because a decision that weighs one policy never asks a store again)
	if (VP64_SPEED_SPOIL_NOW("PO1.reuse", VP64_SPEED_PO1_SPOIL))
		iKept += 1000;
#  endif
	VP64_SPEED_CHECK_K("PO1", "CvPolicyAI::WeightPolicyAttributes", iKept, iOrig, pPlayer->GetID(), (int)eKind, iInfo, 0);
	return iOrig;
#else
	return iKept;
#endif
}
}
#endif
#line 71
