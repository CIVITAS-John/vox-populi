/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#pragma once

//
//  AUTHOR:  Casey O'Toole  --  8/21/2002
//
//  PURPOSE: A* Pathfinding - based off of A* Explorer from "AI Game Programming Wisdom"
//

#ifndef		CVASTAR_H
#define		CVASTAR_H
#pragma		once

#include "CvAStarNode.h"
#include <queue>
#if defined(VP64_SPEED_P14_VERIFY)
#include "VP64SpeedP14.h"
#endif
#if defined(VP64_SPEED_P5)
// the P5 package (ticket 5322)
#include "VP64SpeedP5.h"
#endif
#line 22
#if defined(VP64_SPEED_P6)
// the P6 package (ticket 5325)
#include "VP64SpeedP6.h"
#endif
#line 22
#if defined(VP64_SPEED_OPENLIST)
// The open-list package (ticket 5329, c5-64bit-patch): the path finder's open list as a binary heap of entries that
// carry PrNodeIsBetter's whole order as packed copies of the node's fields, so no compare reads a node.
// Exact: PrNodeIsBetter is a strict total order on one finder's nodes (total cost, heuristic, Y, X, stop flag; two
// distinct nodes always differ in the last three), every key write to an open node is followed by UpdateOpenNode before
// any other heap step, and nothing outside the heap reads its positions. So every pop returns the unique minimum of the
// open set whatever the queue's layout, and the pop sequence is the stock one (research/08-performance/
// speedup-second-tier-plan.md, section 14, c5-64bit-patch).
// The defines (compile time only, no environment switch):
//   VP64_SPEED_OPENLIST          GetBest, UpdateOpenNode, AddToOpen, Reset and DeInit use the heap below, not m_openNodes.
//   VP64_SPEED_OPENLIST_VERIFY   the stock heap runs and is played; the new heap runs beside it (its positions in a side
//                                table) and is checked: OL.pop (every pop: the stock pop's node), OL.cmp (every compare:
//                                the packed-key answer equals PrNodeIsBetter's and both entries' keys are fresh),
//                                OL.distinct (every compare: two distinct nodes never compare equal, the claim the
//                                package rests on), OL.size (each search's end: both heaps hold as many nodes). Counts:
//                                OL.push, OL.dec, OL.keytie (pops whose (total, heuristic) equals the runner-up's),
//                                OL.tail (compares the packed keys leave to the tail), OL.max.<n> (searches by their
//                                largest open list), OL.search.unit / OL.search.other (searches by cost function).
//   VP64_SPEED_OPENLIST_MEASURE=<MB>  with VERIFY: the heap operations of every VP64_SPEED_OPENLIST_MEASURE_EVERY-th
//                                search (default 16) go to VP64OpenListOps-<pid>.bin in VP64_SPEED_DIR, at most <MB> MB a
//                                process, for the offline replay harness (perf/evidence/0562/5329/).
//   VP64_SPEED_OPENLIST_SPOIL=n  with VERIFY: the n-th check of each checked row is reported wrong (the game unchanged).
//   VP64_SPEED_OPENLIST_SPOIL_EVERY=n  without VERIFY: every n-th pop returns the runner-up instead of the best node.
// VP64 OPENLIST HEAP BEGIN (perf/evidence/0562/5329/olharness compiles the text between these markers as it stands)
namespace VP64OpenList
{
	// one entry (24 bytes): PrNodeIsBetter's order packed into two unsigned words, compared as (uKey, uTail), and the
	// node. uKey: total cost, then heuristic (each 32-bit signed value with its sign bit flipped); uTail: Y, then X (each
	// 16-bit signed value with its sign bit flipped), then the stop flag. The unsigned order of (uKey, uTail) equals
	// PrNodeIsBetter's order for every value of the five fields.
	struct Entry
	{
		unsigned long long uKey;
		unsigned long long uTail;
		CvAStarNode* pNode;
	};

	inline unsigned long long Key(const CvAStarNode* p)
	{
		static_assert(sizeof(p->m_iTotalCost) == 4 && sizeof(p->m_iHeuristicCost) == 4, "the packed key needs 32-bit costs");
		return ((unsigned long long)((unsigned int)p->m_iTotalCost ^ 0x80000000u) << 32) |
			(unsigned long long)((unsigned int)p->m_iHeuristicCost ^ 0x80000000u);
	}

	inline unsigned long long Tail(const CvAStarNode* p)
	{
		static_assert(sizeof(p->m_iX) == 2 && sizeof(p->m_iY) == 2, "the packed tail needs 16-bit coordinates");
		return ((unsigned long long)((unsigned short)p->m_iY ^ 0x8000u) << 17) |
			((unsigned long long)((unsigned short)p->m_iX ^ 0x8000u) << 1) | (p->m_bIsStopNode ? 1ull : 0ull);
	}

	// positions kept in the node (the product build)
	struct NodePos
	{
		int Get(const CvAStarNode* p) const { return p->m_iOpenListIndex; }
		void Set(CvAStarNode* p, int i) { p->m_iOpenListIndex = i; }
	};

	// no checks (the product build)
	struct NoCheck
	{
		void OnCompare(const Entry&, const Entry&, bool) {}
		void OnPush(const CvAStarNode*, size_t) {}
		void OnPop(const CvAStarNode*, const Entry*) {}
		void OnUpdate(const CvAStarNode*) {}
		bool SpoilPop() { return false; }
	};

	// a binary min-heap under PrNodeIsBetter's order: the best node at index 0, the children of i at 2i+1 and 2i+2
	template <class TPos, class TCheck>
	class Heap2
	{
	public:
		bool empty() const { return m_v.empty(); }
		size_t size() const { return m_v.size(); }
		CvAStarNode* node(size_t i) const { return m_v[i].pNode; }
		void clear() { m_v.clear(); }
		TPos& pos() { return m_pos; }
		TCheck& check() { return m_check; }

		void push(CvAStarNode* p)
		{
			Entry e;
			e.uKey = Key(p);
			e.uTail = Tail(p);
			e.pNode = p;
			m_v.push_back(e);
			m_check.OnPush(p, m_v.size());
			up((int)m_v.size() - 1, e);
		}

		// removes and returns the best node; NULL when the heap is empty
		CvAStarNode* pop()
		{
			if (m_v.empty())
				return NULL;
			if (m_v.size() > 1 && m_check.SpoilPop())
			{
				// negative control only: the runner-up (the root's best child) is swapped to the root and popped; the
				// best node stays a valid child there and rises back to the root below
				const int c = bestChild(0, (int)m_v.size());
				const Entry t = m_v[0];
				m_v[0] = m_v[c];
				m_v[c] = t;
				m_pos.Set(m_v[0].pNode, 0);
				m_pos.Set(m_v[c].pNode, c);
			}
			CvAStarNode* pBest = m_v[0].pNode;
			const Entry last = m_v.back();
			m_v.pop_back();
			if (!m_v.empty())
				down(0, last);
			m_check.OnPop(pBest, m_v.empty() ? NULL : &m_v[0]);
			return pBest;
		}

		// restores the order after an open node's cost changed (both packed words refreshed from the node)
		void update(CvAStarNode* p)
		{
			const int i = m_pos.Get(p);
			m_v[i].uKey = Key(p);
			m_v[i].uTail = Tail(p);
			m_check.OnUpdate(p);
			const Entry e = m_v[i];
			if (up(i, e) == i)
				down(i, e);
		}

	private:
		// true when a is worse than b (PrNodeIsBetter's sense): the packed keys decide, the packed tails on equal keys
		bool worse(const Entry& a, const Entry& b)
		{
			const bool bWorse = (a.uKey != b.uKey) ? (a.uKey > b.uKey) : (a.uTail > b.uTail);
			m_check.OnCompare(a, b, bWorse);
			return bWorse;
		}

		int up(int i, const Entry& e)
		{
			while (i > 0)
			{
				const int iParent = (i - 1) >> 1;
				if (!worse(m_v[iParent], e))
					break;
				m_v[i] = m_v[iParent];
				m_pos.Set(m_v[i].pNode, i);
				i = iParent;
			}
			m_v[i] = e;
			m_pos.Set(e.pNode, i);
			return i;
		}

		int bestChild(int i, int n)
		{
			const int c = 2 * i + 1;
			return (c + 1 < n && worse(m_v[c], m_v[c + 1])) ? c + 1 : c;
		}

		void down(int i, const Entry& e)
		{
			const int n = (int)m_v.size();
			while (2 * i + 1 < n)
			{
				const int c = bestChild(i, n);
				if (!worse(e, m_v[c]))
					break;
				m_v[i] = m_v[c];
				m_pos.Set(m_v[i].pNode, i);
				i = c;
			}
			m_v[i] = e;
			m_pos.Set(e.pNode, i);
		}

		std::vector<Entry> m_v;
		TPos m_pos;
		TCheck m_check;
	};
}
// VP64 OPENLIST HEAP END
#if defined(VP64_SPEED_OPENLIST_VERIFY)
namespace VP64OpenList
{
	// the new heap's positions in the verify build (the stock heap keeps m_iOpenListIndex): one int per node of the
	// finder, by (x, y, stop flag), which stay fixed while a node is open
	struct SidePos
	{
		std::vector<int> v;
		int iRows;
		SidePos() : iRows(0) {}
		void Init(int iColumns, int iRowsIn)
		{
			iRows = iRowsIn;
			const size_t n = (size_t)iColumns * (size_t)iRowsIn * 2;
			if (v.size() != n)
				v.assign(n, -1);
		}
		size_t Id(const CvAStarNode* p) const { return ((size_t)p->m_iX * (size_t)iRows + (size_t)p->m_iY) * 2 + (p->m_bIsStopNode ? 1 : 0); }
		int Get(const CvAStarNode* p) const { return v[Id(p)]; }
		void Set(CvAStarNode* p, int i) { v[Id(p)] = i; }
	};

	// the verify build's checks and counts (defined in CvAStar.cpp); one per finder object
	struct VerifyCheck
	{
		size_t nMax;					// this search's largest open list
		bool bSearch;					// a search has started (StartSearch) and not been ended
		bool bUnit;						// it is a unit path search (cost function PathCost)
#if defined(VP64_SPEED_OPENLIST_MEASURE)
		std::vector<int> vOps;			// this search's recorded operations, 4 ints each (written at the search's end)
		bool bRecord;
		unsigned int uSearch;
#endif
		VerifyCheck();
		void OnCompare(const Entry& a, const Entry& b, bool bWorse);
		void OnPush(const CvAStarNode* p, size_t n);
		void OnPop(const CvAStarNode* p, const Entry* pNext);
		void OnUpdate(const CvAStarNode* p);
		bool SpoilPop() { return false; }
		void StartSearch(bool bUnit, int iColumns, int iRows);
		void EndSearch(size_t nStockOpen, size_t nNewOpen);
	};
}
typedef VP64OpenList::Heap2<VP64OpenList::SidePos, VP64OpenList::VerifyCheck> VP64OpenHeap;
#elif defined(VP64_SPEED_OPENLIST_SPOIL_EVERY)
namespace VP64OpenList
{
	// the identity job's negative control: every n-th pop returns the runner-up (CvAStar.cpp)
	struct SpoilEveryCheck : public NoCheck
	{
		bool SpoilPop();
	};
}
typedef VP64OpenList::Heap2<VP64OpenList::NodePos, VP64OpenList::SpoilEveryCheck> VP64OpenHeap;
#else
typedef VP64OpenList::Heap2<VP64OpenList::NodePos, VP64OpenList::NoCheck> VP64OpenHeap;
#endif
#endif
#line 22

class CvAStar;
typedef int(*CvAPointFunc)(int, int, const SPathFinderUserData&, const CvAStar*);
typedef int(*CvAHeuristic)(int, int, int, int, int, int, int);
typedef int(*CvAStarFunc)(CvAStarNode*, CvAStarNode*, CvAStarNodeAddOp, const SPathFinderUserData&, CvAStar*);
typedef int(*CvAStarConst1Func)(const CvAStarNode*, const CvAStarNode*, const SPathFinderUserData&, CvAStar*);
typedef int(*CvAStarConst2Func)(const CvAStarNode*, const CvAStarNode*, const SPathFinderUserData&, const CvAStar*);
typedef int(*CvAGetExtraChildren)(const CvAStarNode*, const CvAStar*, vector<pair<int,int>>&);
typedef void(*CvABegin)(const SPathFinderUserData&, CvAStar*);
typedef void(*CvAEnd)(const SPathFinderUserData&, CvAStar*);

enum TurnCountMode
{
	TC_GAMECORE,	//turns start at zero, continue with one after turn end
	TC_UI,			//turns start at zero, continue with one at turn end
	TC_DEBUG		//turns are in fact move costs. needs a modified PathHelpManager.lua to show it in the UI
};

enum NodeState
{
	NS_INITIAL_FINAL = 0,
	NS_CURRENT = 1,
	NS_VALID = 2,
	NS_INVALID = 3,
	NS_OBSOLETE = 4,
	NS_FORBIDDEN = 5,
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
//  CLASS:      CvAStar
//
//  DESC:       Generic pathfinding algorithm
//
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvAStar
{

	//--------------------------------------- PUBLIC METHODS -------------------------------------------
public:
	CvAStar();
	~CvAStar();

	// allocate memory
	virtual void Initialize(int iColumns, int iRows, bool bWrapX, bool bWrapY);
	virtual void DeInit();
	virtual bool IsInitialized(int iXstart, int iYstart, int iXdest, int iYdest);

	// Generates a path
	bool FindPathWithCurrentConfiguration(int iXstart, int iYstart, int iXdest, int iYdest);

	// Verifies if the given path is still valid
	bool VerifyPath(const SPath& path);

	// Get the result
	SPath GetCurrentPath(TurnCountMode eMode) const;

	inline bool HaveFlag(int iFlag) const
	{
		return ((m_sData.iFlags & iFlag)==iFlag);
	}

	const char* GetName() const { return m_strName.c_str(); }
	void SetName(const char* pName) { m_strName = pName; }

	const void* GetScratchBuffer() const { return m_ScratchBuffer; }
	void* GetScratchBufferDirty() { return m_ScratchBuffer; }

	inline void SetTempResult(int iMoves, int iTurns)
	{ 
		m_iMovesCached = iMoves; m_iTurnsCached = iTurns;
	}
	inline int GetCachedMoveCount() const
	{ 
		return m_iMovesCached;
	}
	inline int GetCachedTurnCount() const
	{ 
		return m_iTurnsCached;
	}

	inline int GetStartX() const
	{
		return m_iXstart;
	}

	inline int GetStartY() const
	{
		return m_iYstart;
	}

	inline int GetDestX() const
	{
		return m_iXdest;
	}

	inline int GetDestY() const
	{
		return m_iYdest;
	}

	inline bool IsPathStart(int iX, int iY) const
	{
		return ((m_iXstart == iX) && (m_iYstart == iY));
	}

	inline bool IsPathDest(int iX, int iY) const
	{
		return DestinationReached(iX,iY);
	}

	inline bool HasValidDestination() const
	{
		return isValid(m_iXdest,m_iYdest);
	}

	inline unsigned int GetCurrentGenerationID() const
	{
		return m_iCurrentGenerationID;
	}

	inline bool IsAirliftCitiesChecked() const
	{
		return m_bAirliftCitiesChecked;
	}
	inline void SetAirliftCitiesChecked(bool bNewValue)
	{
		m_bAirliftCitiesChecked = bNewValue;
	}

	inline bool IsAirliftImprovementsChecked() const
	{
		return m_bAirliftImprovementsChecked;
	}
	inline void SetAirliftImprovementsChecked(bool bNewValue)
	{
		m_bAirliftImprovementsChecked = bNewValue;
	}

	inline bool IsSealiftCitiesChecked() const
	{
		return m_bSealiftCitiesChecked;
	}
	inline void SetSealiftCitiesChecked(bool bNewValue)
	{
		m_bSealiftCitiesChecked = bNewValue;
	}

	inline bool IsChangePortCitiesChecked() const
	{
		return m_bChangePortCitiesChecked;
	}
	inline void SetChangePortCitiesChecked(bool bNewValue)
	{
		m_bChangePortCitiesChecked = bNewValue;
	}

	int GetExtraChildren(const CvAStarNode* node, vector<pair<int,int>>& out) const;

	void AddToOpen(CvAStarNode* addnode);

	inline const SPathFinderUserData& GetData() const
	{
		return m_sData;
	}

	//has to be public for the free functions to access it
	const CvAStarNode* GetNode(int iCol, int iRow) const;
	CvAStarNode* GetNodeMutable(int iCol, int iRow) const;

	inline bool IsApproximateMode() const
	{
		return HaveFlag(CvUnit::MOVEFLAG_APPROX_TARGET_RING1) || HaveFlag(CvUnit::MOVEFLAG_APPROX_TARGET_RING2);
	}

	virtual bool CanEndTurnAtNode(const CvAStarNode* temp) const = 0;
	virtual bool CommonNeighborIsPassable(const CvAStarNode* a, const CvAStarNode* b) const = 0;
	virtual bool AddStopNodeIfRequired(const CvAStarNode* current, const CvAStarNode* next) = 0;
	virtual bool DestinationReached(int iToX, int iToY) const = 0;
	virtual void NodeAddedToPath(CvAStarNode* parent, CvAStarNode* node, int iKnownCost, CvAStarNodeAddOp operation) = 0;
#if defined(VP64_SPEED_DANGER)
	// the enemy-reach cache (VP64SpeedDanger.h): the nodes the last search closed, read for an entry's region
	const std::vector<CvAStarNode*>& VP64ClosedNodes() const { return m_closedNodes; }
#endif
#if defined(VP64_SPEED_MISSIONARY)
	// ticket 0965 (c5-64bit-patch): the missionary target choice reads the plots its failed searches closed. True when
	// the last search ran and ended with its open list empty (FindPathWithCurrentConfiguration's "search exhausted"):
	// m_pBest is NULL then and the closed list holds the start node at least; a search refused before its start node
	// (no valid destination, a refused configuration) leaves the closed list empty, a found path leaves m_pBest set.
	bool VP64MissionaryLastSearchExhausted() const { return m_pBest == NULL && !m_closedNodes.empty(); }
	const std::vector<CvAStarNode*>& VP64MissionaryClosedNodes() const { return m_closedNodes; }
#endif
#if defined(VP64_SPEED_P14_VERIFY)
	// Vox Deorum: keep verification data with its finder. VC9 cannot store a vector in TLS.
	mutable std::vector<VP64P14::Shadow> m_vVP64P14Shadow;
#endif
#line 206
#if defined(VP64_SPEED_P5)
	// the P5 package (VP64SpeedP5.h, ticket 5322): this finder's per-plot memos of one search (PF14) and the
	// destination table of GetMultiplePaths (PF15). Owned by the finder object; live only inside one search, which
	// neither lets go of the game-core lock nor raises a hook.
	VP64P5::FinderData& VP64P5Data() const { return m_kVP64P5; }
	VP64P5::PlotMemo& VP64P5Memo(const CvAStarNode* node) const
	{
		const size_t nCells = (size_t)m_iColumns * (size_t)m_iRows;
		if (m_kVP64P5.vMemo.size() != nCells)
			m_kVP64P5.vMemo.assign(nCells, VP64P5::PlotMemo());
		return m_kVP64P5.vMemo[(size_t)node->m_iX * (size_t)m_iRows + (size_t)node->m_iY];
	}
	// PF12: a fresh stamp for one extra-children list (0 is never a live stamp; on the wrap every memo's mark is cleared)
	unsigned int VP64P5NextSeen() const
	{
		if (++m_kVP64P5.uSeenStamp == 0)
		{
			for (size_t i = 0; i < m_kVP64P5.vMemo.size(); i++)
				m_kVP64P5.vMemo[i].uSeen = 0;
			m_kVP64P5.uSeenStamp = 1;
		}
		return m_kVP64P5.uSeenStamp;
	}
	mutable VP64P5::FinderData m_kVP64P5;
#endif
#line 206
#if defined(VP64_SPEED_P6)
	// the P6 package (VP64SpeedP6.h, ticket 5325): this finder's kept unit inputs of one unit path search (PF1) and its
	// per-plot end-turn terms (PF1). Owned by the finder object; live only inside one search, which neither lets go of
	// the game-core lock nor raises a hook (the package's guard).
	VP64P6::FinderData& VP64P6Data() const { return m_kVP64P6; }
	VP64P6::PlotMemo& VP64P6Memo(int iX, int iY) const
	{
		const size_t nCells = (size_t)m_iColumns * (size_t)m_iRows;
		if (m_kVP64P6.vMemo.size() != nCells)
			m_kVP64P6.vMemo.assign(nCells, VP64P6::PlotMemo());
		return m_kVP64P6.vMemo[(size_t)iX * (size_t)m_iRows + (size_t)iY];
	}
	// true when this search's kept data are filled and the package may act
	bool VP64P6Active() const { return m_kVP64P6.bAllowed && m_kVP64P6.uKeepGen == m_iCurrentGenerationID; }
	mutable VP64P6::FinderData m_kVP64P6;
#endif
#line 206

	//--------------------------------------- PROTECTED FUNCTIONS -------------------------------------------
protected:

	// Pure virtual method to set up function pointers. needs to be implemented in derived class
	virtual bool Configure(const SPathFinderUserData& config) = 0;

	// Failsafe. Check if the passed flags make sense
	virtual void SanitizeFlags() = 0;

	virtual void SetFunctionPointers(CvAPointFunc DestValidFunc, CvAHeuristic HeuristicFunc, CvAStarConst1Func CostFunc, CvAStarConst2Func ValidFunc,  
		CvAGetExtraChildren GetExtraChildrenFunc, CvABegin InitializeFunc, CvAEnd UninitializeFunc);

	void Reset();

	CvAStarNode* GetBest();
	void UpdateOpenNode(CvAStarNode* node);
	void SiftUpOpenNode(int iIndex);
	void SiftDownOpenNode(int iIndex);

	void CreateChildren(CvAStarNode* node);
	NodeState LinkChild(CvAStarNode* node, CvAStarNode* check);
	void UpdateDownstreamNodes(CvAStarNode* node);

	int xRange(int iX) const;
	int yRange(int iY) const;
	bool isValid(int iX, int iY) const;

	void PrecalcNeighbors(CvAStarNode* node);

	int udFunc(CvAStarConst1Func func, const CvAStarNode* param1, const CvAStarNode* param2, const SPathFinderUserData& data);
	int udFunc(CvAStarConst2Func func, const CvAStarNode* param1, const CvAStarNode* param2, const SPathFinderUserData& data) const;

	//--------------------------------------- PROTECTED DATA -------------------------------------------

	CvAPointFunc udDestValid;				    // Determines destination is valid
	CvAHeuristic udHeuristic;				    // Determines heuristic cost
	CvAStarConst1Func udCost;					// Called when cost value is need
	CvAStarConst2Func udValid;					// Called to check validity of a coordinate
	CvAGetExtraChildren udGetExtraChildrenFunc; // Get the extra children nodes
	CvABegin udInitializeFunc;					// Called at the start, to initialize any run specific data
	CvAEnd udUninitializeFunc;					// Called at the end to uninitialize any run specific data

	SPathFinderUserData m_sData;				// Data passed back to functions
	unsigned int m_iCurrentGenerationID;		// the cache in each node is tagged with a generation ID which is incremented for each call

	int m_iColumns;	
	int m_iRows;
	int m_iXstart;
	int m_iYstart;
	int m_iXdest;
	int m_iYdest;
	int m_iDestHitCount;

	bool m_bWrapX;
	bool m_bWrapY;

	//vector performance is better than lists! open nodes form a binary heap with the best node first
	std::vector<CvAStarNode*> m_openNodes;
	std::vector<CvAStarNode*> m_closedNodes;
#if defined(VP64_SPEED_OPENLIST)
	// the open-list package (ticket 5329): the open list as a binary heap of packed entries (in the verify build beside
	// m_openNodes, which is played). Owned by the finder object; live only inside one search
	VP64OpenHeap m_vp64Open;
#endif
#line 266

	//children of all nodes in the current search, each node's children stored contiguously
	//(one buffer per pathfinder instead of one heap block per node)
	std::vector<CvAStarNode*> m_childNodes;

	// The best node - just popped from open nodes. walking backwards from here gives the current path
	CvAStarNode* m_pBest;

	int m_iProcessedNodes;			// for statistics
	int m_iTestedNodes;
	int m_iRounds;

	CvAStarNode** m_ppaaNodes;
	CvAStarNode** m_ppaaNeighbors;

	// Scratch buffer
	char  m_ScratchBuffer[512];	// Will NOT be modified directly by CvAStar

	int m_iBasicPlotCost;		// for length normalization

	int m_iMovesCached;			// don't calculate this twice per node
	int m_iTurnsCached;

	bool m_bAirliftCitiesChecked; // performance: we need to evaluate airlift targets only the first time we're on a plot that allows airlift from
	bool m_bAirliftImprovementsChecked; // we need two cached values for airlift: improvements can always be targeted, but cities only when airlifting from a city, not when airlifting from an improvement
	bool m_bSealiftCitiesChecked;
	bool m_bSealiftImprovementsChecked;
	bool m_bChangePortCitiesChecked; // performance: we need to evaluate great admiral targets only the first time we're on a plot that allows changing ports

	//for debugging
	CvString m_strName;
};

//-------------------------------------------------------------------------------------------------
// Derived class with some additional convenience functions
//-------------------------------------------------------------------------------------------------
class CvPathFinder : public CvAStar
{
public:
	virtual SPath GetPath(int iXstart, int iYstart, int iXdest, int iYdest, const SPathFinderUserData& data, TurnCountMode eMode=TC_GAMECORE);
	virtual SPath GetPath(const CvPlot* pStartPlot, const CvPlot* pEndPlot, const SPathFinderUserData& data, TurnCountMode eMode=TC_GAMECORE);
	virtual bool DoesPathExist(int iXstart, int iYstart, int iXdest, int iYdest, const SPathFinderUserData& data);
	virtual bool DoesPathExist(const CvPlot* pStartPlot, const CvPlot* pEndPlot, const SPathFinderUserData& data);
	virtual int GetPathLengthInPlots(int iXstart, int iYstart, int iXdest, int iYdest, const SPathFinderUserData& data);
	virtual int GetPathLengthInPlots(const CvPlot* pStartPlot, const CvPlot* pEndPlot, const SPathFinderUserData& data);
	virtual int GetPathLengthInTurns(int iXstart, int iYstart, int iXdest, int iYdest, const SPathFinderUserData& data);
	virtual int GetPathLengthInTurns(const CvPlot* pStartPlot, const CvPlot* pEndPlot, const SPathFinderUserData& data);
	virtual ReachablePlots GetPlotsInReach(int iXstart, int iYstart, const SPathFinderUserData& data);
	virtual ReachablePlots GetPlotsInReach(const CvPlot* pStartPlot, const SPathFinderUserData& data);
	virtual map<int,SPath> GetMultiplePaths(const CvPlot* pStartPlot, vector<CvPlot*> vDestPlots, const SPathFinderUserData& data);
	virtual bool DestinationReached(int iToX, int iToY) const;
};

//-------------------------------------------------------------------------------------------------
// Derived class for abstract pathfinding without complex unit movement rules
//-------------------------------------------------------------------------------------------------
class CvStepFinder : public CvPathFinder
{
#if !defined(_WIN64) && !defined(__LP64__)
public:
	// Vox Deorum: upstreamed https://github.com/VoxPopuliTeam/Vox-Populi/pull/13879
	// Vox Deorum: Reuse the last land or sea search for this city while its inputs still match.
	map<int, SPath> GetTradePaths(const CvPlot* origin, const vector<CvPlot*>& destinations, const SPathFinderUserData& data);
	// Start with an empty search cache.
	CvStepFinder() : m_tradeSearchBytes(0) {}
	// Drop the search results when the map changes.
	virtual void DeInit();

private:
	struct TradeSearch
	{
		int range;
		unsigned int abilities;
		vector<int> destinations;
		vector<int> plots;
		vector<unsigned long long> inputs;
		map<int, SPath> paths;
		// Estimate retained storage for the 32-bit cache budget.
		size_t bytes() const;
	};
	typedef map<pair<int, PathType>, TradeSearch> TradeSearches;
	TradeSearches m_tradeSearches;
	size_t m_tradeSearchBytes;
#endif

	virtual bool CanEndTurnAtNode(const CvAStarNode* temp) const;
	virtual bool CommonNeighborIsPassable(const CvAStarNode* a, const CvAStarNode* b) const;
	virtual bool AddStopNodeIfRequired(const CvAStarNode* current, const CvAStarNode* next);
	virtual void NodeAddedToPath(CvAStarNode* parent, CvAStarNode* node, int iKnownCost, CvAStarNodeAddOp operation);

protected:
	virtual bool Configure(const SPathFinderUserData& config);
	virtual void SanitizeFlags() {} //no-op
};

//-------------------------------------------------------------------------------------------------
// Since units may stop at any point on their path before their movement points are exhausted, we need to have two layers of nodes, one with a hypothetical stop, one without.
// Usecase is eg a unit blocking a road tile, so we cannot end the turn there. The best solution is to waste some movement points and pass the blocking unit in the next turn.
//-------------------------------------------------------------------------------------------------
class CvTwoLayerPathFinder: public CvPathFinder
{
public:
	CvTwoLayerPathFinder();
	~CvTwoLayerPathFinder();

	virtual void Initialize(int iColumns, int iRows, bool bWrapX, bool bWrapY);
	virtual void DeInit();

	//has to be public for the free functions to access it
	CvAStarNode* GetPartialMoveNode(int iCol, int iRow);
	virtual bool CanEndTurnAtNode(const CvAStarNode* temp) const;
	virtual bool CommonNeighborIsPassable(const CvAStarNode* a, const CvAStarNode* b) const;
	virtual bool AddStopNodeIfRequired(const CvAStarNode* current, const CvAStarNode* next);
	virtual void NodeAddedToPath(CvAStarNode* parent, CvAStarNode* node, int iKnownCost, CvAStarNodeAddOp operation);

protected:
	// set the function pointers which do the actual work
	virtual bool Configure(const SPathFinderUserData& config);
	// Failsafe. Check if the passed flags make sense
	virtual void SanitizeFlags();
private:
	CvAStarNode** m_ppaaPartialMoveNodes;
};

//this is for unit pathfinding (twolayer pathfinder)
int PathDestValid(int iToX, int iToY, const SPathFinderUserData& data, const CvAStar* finder);
int PathValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int PathHeuristic(int iCurrentX, int iCurrentY, int iNextX, int iNextY, int iDestX, int iDestY, int iBaseMoves);
int PathCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, CvAStar* finder);

//this is for general pathfinding (step finder)
int StepHeuristic(int iCurrentX, int iCurrentY, int iNextX, int iNextY, int iDestX, int iDestY, int iBaseMoves);
int StepDestValid(int iToX, int iToY, const SPathFinderUserData& data, const CvAStar* finder);
int StepValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int StepValidAnyArea(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int StepValidWide(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int StepCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, CvAStar* finder);
ReachablePlots GetPlotsInReachSimple(const CvPlot* pStartPlot, const SPathFinderUserData& data);

int CityConnectionLandValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int CityConnectionGetExtraChildren(const CvAStarNode* node, const CvAStar* finder, vector<pair<int,int>>& out);
int CityConnectionLandGetExtraChildren(const CvAStarNode* node, const CvAStar* finder, vector<pair<int, int>>& out);
int UnitPathGetExtraChildren(const CvAStarNode* node, const CvAStar* finder, vector<pair<int, int>>& out);
int CityConnectionWaterValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);

int AreaValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int LandmassValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int ContinentValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData&, const CvAStar*);

int InfluenceDestValid(int iToX, int iToY, const SPathFinderUserData& data, const CvAStar* finder);
int InfluenceValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int InfluenceCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, CvAStar* finder);

int BuildRouteCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, CvAStar* finder);
int BuildRouteValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
void InvalidateRouteSearchMemo();

int RebaseValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int RebaseGetExtraChildren(const CvAStarNode* node, const CvAStar* finder, vector<pair<int,int>>& out);

int TradePathLandCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, CvAStar* finder);
int TradePathLandValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int TradePathWaterCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, CvAStar* finder);
int TradePathWaterValid(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);

void UnitPathInitialize(const SPathFinderUserData& data, CvAStar* finder);
void UnitPathUninitialize(const SPathFinderUserData& data, CvAStar* finder);
void TradePathInitialize(const SPathFinderUserData& data, CvAStar* finder);
void TradePathUninitialize(const SPathFinderUserData& data, CvAStar* finder);

int ArmyStepCost(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, CvAStar* finder);
int ArmyStepValidLand(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int ArmyStepValidWater(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);
int ArmyStepValidMixed(const CvAStarNode* parent, const CvAStarNode* node, const SPathFinderUserData& data, const CvAStar* finder);

//helper functions
bool IsPlotConnectedToPlot(PlayerTypes ePlayer, CvPlot* pFromPlot, CvPlot* pToPlot, RouteTypes eRestrictRoute = ROUTE_ANY, bool bAllowHarbors = true, bool bUseRivers = true, bool bAssumeOpenBorders = false, SPath* pPathOut = NULL);

namespace PathHelpers
{
	CvPlot* GetXPlotsFromEnd(const SPath& path, int iPlotsFromEnd, bool bLeaveEnemyTerritory);
	int CountPlotsOwnedByXInPath(const SPath& path, PlayerTypes ePlayer);
	int CountPlotsOwnedAnyoneInPath(const SPath& path, PlayerTypes eExceptPlayer);
	CvPlot* GetPathFirstPlot(const SPath& path);
	CvPlot* GetPathEndFirstTurnPlot(const SPath& path);
	int GetUITurnNumber(const CvUnit* pUnit, const SPathNode& node);
}

#endif	//CVASTAR_H
