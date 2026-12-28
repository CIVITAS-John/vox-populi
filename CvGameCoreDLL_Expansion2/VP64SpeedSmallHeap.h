// VP64SpeedSmallHeap.h: the marker of VP64_SPEED_SMALLHEAP (ticket 5181), small heap blocks the 64-bit build no longer
// makes at the call sites that made the most of them in an AI turn. Nothing includes this file: tools/x64-dll/build.py
// gives a source the define when its MARKER_DEFINES lists this header; without the define the DLL is the pin's, and the
// x86 build never defines it.
//
// Every change gives the same results with fewer heap calls (no kept value, nothing cached between calls):
//   CvGlobals::getInfoTypeForString   the key is copied into a per-thread std::string that keeps its capacity, instead
//                                     of a temporary std::string per call (a heap block for keys over 15 characters,
//                                     such as "UNITCOMBAT_RECON" from CvUnit::visibilityRange on every call)
//   CvPathFinder::GetMultiplePaths    a path's node vector reserved once at its exact length; the path moved, not copied,
//                                     into the result
//   AddCityConnectionRiverConnections the river's plot list read in place (CvRiver::GetPlots returns a reference)
//   CvCity::getYieldRateTimes100      the tooltip divider is a literal, not a CvString built on every call
//   CvCity::HasAccessToArea           CvPlot::getAllAdjacentAreas' list read in place
//   CvDiplomacyAI (GetWarAllies, AvoidExchangesWithPlayer, IsUntrustworthy, IsCapitalCapturedBy,
//                  IsHolyCityCapturedBy)  a team's member list read in place, not copied
//   CvDeal::BlockTemporaryForPermanentTrade  the prohibited-item list reserved once; ContainsItemTypes takes it by
//                                     reference
//
// Each block is followed by #line, so every later __LINE__ of the file is the pin's.
#pragma once
