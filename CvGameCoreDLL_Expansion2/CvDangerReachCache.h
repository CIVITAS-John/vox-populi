// A cache of what each unit can reach and attack this turn, used to build the danger maps.
//
// CvDangerPlots asks for every enemy unit's reach with the unit's own full moves. The question does not depend on the
// observer, so all observers of one unit share one answer. An answer is kept for the game turn and used while nothing
// its search read has changed:
//  - the unit itself, compared by value;
//  - its team and player, each with a change counter;
//  - the plots the search visited and their neighbours, each with a stamp per plot and one per team's view of the plot.
//
// Any code that changes something a unit's path search reads must report it here.
// Example: CvTeam::SetAllowsOpenBordersToTeam reports both teams, because their units may now enter each other's territory.
// A missed report leaves stale danger values, which can desynchronize multiplayer games.
#pragma once
#ifndef CV_DANGER_REACH_CACHE_H
#define CV_DANGER_REACH_CACHE_H

#include <vector>
#include "CvAStarNode.h"

class CvUnit;
class CvPlot;

namespace CvDangerReachCache
{
	// something on this plot changed: owner, owning city, city, plot type, terrain, feature, improvement, route,
	// pillage state, recon count or the units on it
	void OnPlotChanged(const CvPlot* pPlot);
	// a river edge changed: the crossing is read from both sides, so the neighbours change too
	void OnRiverChanged(const CvPlot* pPlot);
	// what one team knows or sees of a plot changed
	void OnTeamPlotChanged(const CvPlot* pPlot, int eTeam);
	// the unit itself changed; reported through its plot, which every search of the unit reads
	void OnUnitChanged(const CvUnit* pUnit);
	// a unit moved; either plot may be NULL
	void OnUnitMoved(const CvPlot* pOld, const CvPlot* pNew);
	// a team's or a player's own state changed; a player change also counts for its team
	void OnTeamChanged(int eTeam);
	void OnPlayerChanged(int ePlayer);
	// a rare change that any team's units may notice, such as a player changing teams
	void OnAllTeamsChanged();
	// the rules for entering a player's or a team's territory changed: every plot it owns changes
	void OnPlayerTerritoryChanged(int ePlayer);
	void OnTeamTerritoryChanged(int eTeam);
	// landmass ids may have changed
	void OnLandmassesChanged();

	// a new game turn: empties the cache; caching starts at the first one after a reset
	void StartTurn();
	// the map is going away (load, new game, exit): frees the cache and stops caching
	void Reset();

	// same result as GetAllPlotsInReachThisTurn from the unit's current plot with its full moves
	ReachablePlots GetReach(const CvUnit* pUnit, int iFlags, const PlotIndexContainer& plotsToIgnoreForZOC);
	// the tiles a unit can attack and capture from a reach, worked out without the cache
	void CollectAttackTiles(const CvUnit* pUnit, ReachablePlots& reach, std::vector<int>& attack, std::vector<int>& capture);
	// The tiles the unit can attack and capture from the reach that GetReach just returned for it. Returns false and
	// leaves the lists alone when nothing is kept for that reach; the caller then works them out itself.
	bool GetAttackTiles(const CvUnit* pUnit, ReachablePlots& reach, std::vector<int>& attack, std::vector<int>& capture);

	// For setters that do more than write one member: reports the change at the start and again at every exit.
	class PlotChangeScope
	{
	public:
		explicit PlotChangeScope(const CvPlot* pPlot);
		~PlotChangeScope();
	private:
		int m_iPlot;
	};
	class PlayerChangeScope
	{
	public:
		explicit PlayerChangeScope(int ePlayer);
		~PlayerChangeScope();
	private:
		int m_ePlayer;
	};
	class TeamChangeScope
	{
	public:
		explicit TeamChangeScope(int eTeam);
		~TeamChangeScope();
	private:
		int m_eTeam;
	};
}

#endif // CV_DANGER_REACH_CACHE_H
