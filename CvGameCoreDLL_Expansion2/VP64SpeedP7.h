// VP64SpeedP7.h: speed package P7 (epic 0562, ticket 5324), homeland, builder and military AI, for the 64-bit build.
// Included by CvHomelandAI.cpp, CvBuilderTaskingAI.cpp and CvMilitaryAI.cpp, inside #if defined(VP64_SPEED_P7), after
// VP64SpeedVerify.h. With the define off nothing of it is seen and the DLL is the one without the package.
//
// The GetWeightedDirectives group (CvHomelandAI.cpp, passes only as a group):
//   GWD-REF  the directive list, the ignored directive set, the worker list and the ignored worker set reach the
//            weighting by const reference instead of four copies per call (both callers in ExecuteWorkerMoves; the
//            fast weighting is a file-static function with the same body, so CvHomelandAI.h stays as it is); the
//            directive weight takes its directive by reference. Exact: the callee only reads them and the callers'
//            locals do not change during the call.
//   HL1      IsBestDirectiveForPlot reads the list in place, and after a few scans of one call it visits only the
//            directives of the same plot through a per-call (plot -> directive) index. Exact: the original skips
//            every directive of another plot before reading anything else of it, and its answer is "no qualifying
//            other directive", which does not depend on the order of the visit.
//   HL4      the per-worker tests that do not depend on the directive (getUnit, the ignored set, whether the worker
//            has a region at all) are made once per call, in the worker list's order, when the first directive
//            reaches the worker loop. Exact: nothing in the call changes the units or the regions.
//   HL3      once the danger map has been read in this call (the first GetDanger, which runs the lazy rebuild if one
//            is due, is made in the original order), the build-time bound runs before CanUnitPerformDirective and
//            GetDanger. Exact: the bound drops the pair in both orders with the same values; the skipped calls are
//            pure reads then (no hook: off while MOD_EVENTS_PLOT is on, which raises PlayerCanBuild inside canBuild;
//            no log: off while the builder AI log is on; the danger map is clean on this thread).
// HL7 + HL8 (CvBuilderTaskingAI.cpp, kept values within a worker pass):
//   HL7      CvPlayer::canBuild(adjacent plot, build, true) in ScorePlotBuildBase's adjacent-plot loop is kept per
//            (plot, build) for one pass: GetImprovementDirectives' plot loop and its filters, and each rescoring loop of
//            ExecuteWorkerMoves (between two worker moves). Nothing in a pass changes a plot, a tech, a trait or an
//            improvement count, and canBuild raises no hook while MOD_EVENTS_PLOT is off (PlotCanImprove inside
//            canHaveImprovement); with it on no pass opens.
//   HL8      GetPlotTheftLikelyhood(player, plot) is kept per plot for the same pass (plot teams and owners, the
//            visible diplomatic approaches: the pass writes none of them).
// MI4 + MI3 + MI1 (CvMilitaryAI.cpp):
//   MI4      SetBestTargetApproach: the plain staging-distance test runs before the other per-plot tests (all of them
//            const reads), and a water staging plot is walked once for the naval and the combined approach together
//            (the land approach is 0 there at once, and on a land staging plot both water approaches are). Off while
//            gDebugOutput is set (the original writes a line per approach).
//   MI3      UpdateAttackTargets keeps each (staging plot, target plot, player) approach for the rest of the call.
//   MI1      the forward and the reverse ArmyPathIsGood of one path are answered by one walk at the forward call (the
//            reverse walk visits the same plots of the inverted path; its reads are pure after the forward call).
//
// Defines: VP64_SPEED_P7 (the fast paths); VP64_SPEED_P7_VERIFY (the original runs next to every fast answer, which
// VP64SpeedVerify.h compares as package P7, and the original answer is played); VP64_SPEED_P7_SPOIL=<n> and
// VP64_SPEED_P7_SPOIL_EVERY=<n> (negative controls, counted as the kit's "stores": the n-th, or every n-th, fast answer
// made wrong where it is used, so a verify run always compares it: a kept canBuild answer flipped and a kept theft
// likelyhood swapped IMPOSSIBLE <-> CERTAIN at a re-read (a wrong value spoiled when stored may never be read again: the
// first smoke's G spoil was never caught), the first two usable weighted directives swapped, an approach score +1, a
// kept approach +1 at a re-read, a kept reverse path answer flipped); VP64_SPEED_P7_STATS (the coverage
// counters only). Counters and checks exist only in a statistics build (STATS, VERIFY, SPOIL or SPOIL_EVERY);
// VP64_SPEED_P7 alone writes no file and takes no lock.
// Counter rows in VP64SpeedTotals.csv (`checks` = the count): P7_GWD fast weightings, P7_GWDI index builds (HL1),
// P7_GWDS directive scans by the index, P7_GWDL linear scans by reference, P7_HL4 workers tabled, P7_HL3O pairs in the
// original order, P7_HL3B pairs the bound dropped before CanUnitPerformDirective; P7_HL7P passes opened, P7_HL7X passes
// not opened (EVENTS_PLOT or nested), P7_HL7S canBuild answers stored, P7_HL7H answers read again; P7_HL8S theft answers
// stored, P7_HL8H read again; P7_MI4 fast approach evaluations, P7_MI4W water staging walks fused; P7_MI3H kept approaches
// read, P7_MI3M approaches computed; P7_MI1 fused path walks.
//
// Threads: one thread_local object is added (VP64P7::Kept(): HL7's and HL8's pass table). It is live during a pass,
// across any hook raised inside the pass on that thread; a ui-thread DLL call cannot reach it (its own thread's copy
// has no pass open, and the ui thread never opens one). Everything else lives in locals of one call. The counters go
// through the kit's logger, which takes its own SRW lock.
#pragma once
#ifndef VP64_SPEED_P7_H
#define VP64_SPEED_P7_H

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

#if defined(VP64_SPEED_P7_STATS) || defined(VP64_SPEED_P7_VERIFY) || defined(VP64_SPEED_P7_SPOIL) || defined(VP64_SPEED_P7_SPOIL_EVERY)
#define VP64_SPEED_P7_STATS_ON 1
#endif

#if defined(VP64_SPEED_P7_SPOIL)
#define VP64P7_SPOIL_NOW() VP64_SPEED_SPOIL_NOW("P7", VP64_SPEED_P7_SPOIL)
#elif defined(VP64_SPEED_P7_SPOIL_EVERY)
#define VP64P7_SPOIL_NOW() VP64_SPEED_SPOIL_EVERY("P7", VP64_SPEED_P7_SPOIL_EVERY)
#else
#define VP64P7_SPOIL_NOW() false
#endif

struct VP64P7
{
	// ---------------------------------------------------------------------------------------------------------------
	// counters (statistics builds only)
	static void Count(const char* szCounter, long long n)
	{
#if defined(VP64_SPEED_P7_STATS_ON)
		if (n == 0)
			return;
		const int iTurn = ::vp64speed::Turn();
		::vp64speed::Guard g;
		::vp64speed::Log& kLog = ::vp64speed::Log::Get();
		kLog.Turn(iTurn);
		kLog.Package(szCounter).iChecks += n;
#else
		(void)szCounter;
		(void)n;
#endif
	}

	// ---------------------------------------------------------------------------------------------------------------
	// HL7 + HL8: the pass table of one worker pass of one CvBuilderTaskingAI, per thread
	struct SKept
	{
		const void* pOwner;                     // the CvBuilderTaskingAI whose pass is open on this thread, or NULL
		int iNested;                            // scopes opened inside an open one: they keep the original path
		unsigned int uGen;                      // the open pass's generation; a plot's row is valid while its stamp is it
		int iRowLen;                            // builds per row
		std::vector<unsigned int> aRowStamp;    // per plot
		std::vector<int> aRowAt;                // per plot: offset of its row in aRows
		std::vector<signed char> aRows;         // rows of iRowLen: -1 not asked yet, else canBuild's answer
		std::vector<unsigned int> aTheftStamp;  // per plot
		std::vector<signed char> aTheft;        // per plot: the kept Likelyhood

		SKept() : pOwner(NULL), iNested(0), uGen(0), iRowLen(0) {}
	};

#if !defined(_WIN64)
	// Vox Deorum: VC9 cannot construct vectors in TLS. The outer pass owns the table.
	static SKept*& ActivePass()
	{
		static __declspec(thread) SKept* pActive = NULL;
		return pActive;
	}
#endif

	static SKept& Kept()
	{
#if defined(_WIN64)
		static thread_local SKept s_kept;
		return s_kept;
#else
		return *ActivePass();
#endif
	}

	// one pass: opened by the caller's scope object, closed when it ends
	class PassScope
	{
	public:
		explicit PassScope(const void* pOwner) : m_bOpen(false), m_bNested(false)
		{
#if !defined(_WIN64)
			if (!ActivePass())
				ActivePass() = &m_kept;
#endif
			SKept& k = Kept();
			if (k.pOwner != NULL || k.iNested > 0)
			{
				++k.iNested;
				m_bNested = true;
				Count("P7_HL7X", 1);
				return;
			}
			// canBuild raises PlotCanImprove (and a unit's canBuild PlayerCanBuild) with this option on: keep every call
			if (MOD_EVENTS_PLOT)
			{
				Count("P7_HL7X", 1);
				return;
			}
			const int iPlots = GC.getMap().numPlots();
			if ((int)k.aRowStamp.size() != iPlots)
			{
				k.aRowStamp.assign(iPlots, 0);
				k.aRowAt.assign(iPlots, 0);
				k.aTheftStamp.assign(iPlots, 0);
				k.aTheft.assign(iPlots, 0);
			}
			if (++k.uGen == 0)
			{
				std::fill(k.aRowStamp.begin(), k.aRowStamp.end(), 0u);
				std::fill(k.aTheftStamp.begin(), k.aTheftStamp.end(), 0u);
				k.uGen = 1;
			}
			k.iRowLen = GC.getNumBuildInfos();
			k.aRows.clear();
			k.pOwner = pOwner;
			m_bOpen = true;
			Count("P7_HL7P", 1);
		}

		~PassScope()
		{
			SKept& k = Kept();
			if (m_bNested)
				--k.iNested;
			if (m_bOpen)
				k.pOwner = NULL;
#if !defined(_WIN64)
			if (ActivePass() == &m_kept)
				ActivePass() = NULL;
#endif
		}

	private:
#if !defined(_WIN64)
		SKept m_kept;
#endif
		bool m_bOpen;
		bool m_bNested;
		PassScope(const PassScope&);
		PassScope& operator=(const PassScope&);
	};

	// the offset of the plot's canBuild row in Kept().aRows (made on first use), or -1 when no pass of this owner is open
	static int Row(const void* pOwner, int iPlot)
	{
#if !defined(_WIN64)
		if (!ActivePass())
			return -1;
#endif
		SKept& k = Kept();
		if (k.pOwner == NULL || k.pOwner != pOwner || k.iNested > 0)
			return -1;
		if (k.aRowStamp[iPlot] != k.uGen)
		{
			k.aRowStamp[iPlot] = k.uGen;
			k.aRowAt[iPlot] = (int)k.aRows.size();
			k.aRows.resize(k.aRows.size() + k.iRowLen, (signed char)-1);
		}
		return k.aRowAt[iPlot];
	}

	// the kept theft likelyhood of the plot: true and iValue when kept; else false (bOpen: a pass of this owner is open)
	static bool Theft(const void* pOwner, int iPlot, int& iValue, bool& bOpen)
	{
#if !defined(_WIN64)
		if (!ActivePass())
		{
			bOpen = false;
			return false;
		}
#endif
		SKept& k = Kept();
		bOpen = (k.pOwner != NULL && k.pOwner == pOwner && k.iNested == 0);
		if (!bOpen || k.aTheftStamp[iPlot] != k.uGen)
			return false;
		iValue = k.aTheft[iPlot];
		return true;
	}

	static void KeepTheft(int iPlot, int iValue)
	{
		SKept& k = Kept();
		k.aTheftStamp[iPlot] = k.uGen;
		k.aTheft[iPlot] = (signed char)iValue;
	}
};

#endif // VP64_SPEED_P7_H
