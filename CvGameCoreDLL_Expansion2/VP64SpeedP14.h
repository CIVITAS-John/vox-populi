// VP64SpeedP14.h: the P14 package of the x64 speedup work, "path finder neighbour fills" (c5-64bit-patch, ticket 5326,
// epic 0562). x64 fork only. Seen only inside `#if defined(VP64_SPEED_P14)` (CvAStar.cpp includes it): with the define
// off this file is not included and the DLL is the base's (perf/speed-p6).
//
// Every item is exact: the game with the define on is the game with it off. Both work only in the unit path finder
// (the two-layer finder, PathCost / PathValid).
//   PF5   CvAStar::CreateChildren fills each direct child just before its first read (P6 reads the child's cache
//         before PathValid; PathValid, the extra-children loop and CommonNeighborIsPassable now fill lazily of their
//         own). A fill is a function of the plot, the unit, its team and the search's flags and destination, none of
//         which a search writes, and it does nothing when the node already carries this search's generation id (A10's
//         32-bit stamp), so a node is filled once per search with the same value; every cache read in a unit search is
//         of a node that is filled on this route first (the node being expanded, its children, the refreshed extra
//         children, CommonNeighborIsPassable's own refresh, the stop node's copy, linked or closed nodes).
//   PF7   A node never expanded fills none (that is PF5's route); a "dead" node that reaches CreateChildren (no moves
//         left and the turn limit reached; the early return there skips dead nodes without transport, extra children
//         included: LinkChild returns NS_FORBIDDEN at its first test for every child, before any read or write, and
//         AddStopNodeIfRequired returns false at its first test) runs no direct-child step at all: no fill, no PathValid,
//         no LinkChild, no AddStopNodeIfRequired (only the debug counter of tested nodes is kept). The extra children
//         of a dead node with transport stay stock (their listing sets the finder's airlift and port flags). Not while
//         path finder logging is on.
// Guard of both: the skipped fills and the skipped PathValid calls must raise no Lua hook. They can only through:
// MOD_EVENTS_AIRLIFT (getAirliftFromPlot, getAirliftToPlot), MOD_EVENTS_SEALIFT (getSealiftFromPlot, getSealiftToPlot),
// MOD_EVENTS_CITY_AIRLIFT / MOD_EVENTS_CITY_SEALIFT (CvCity::CanAirlift / CanSealift), MOD_EVENTS_CAN_MOVE_INTO with
// the unit class's SendCanMoveIntoEvent (canMoveInto, from PathValid and the lift targets), and an air unit
// (canEnterTerrain -> canLoad's CanLoadAt Lua call, canMoveInto -> canRangeStrikeAt / canRebaseAt). A unit search with
// any of these runs the stock code throughout. All four options are 0 in the Community Patch's NewCustomModOptions.xml
// (EVENTS_CITY_SEALIFT is not listed there: 0).
//
// No state in the product build: the guard is computed from the options and the search's unit at each use (the same
// answer during one search).
//
// The defines (compile time only, no environment switch):
//   VP64_SPEED_P14             the items above.
//   VP64_SPEED_P14_VERIFY      the deferred route is played (so that a read of a cache the route did not fill shows);
//                              beside each fill the same fill is computed independently into a node copy and compared
//                              (P14.PF5: same value, P14.PF5fill counts the fills); every cache read in the unit
//                              callbacks checks that the node carries this search's generation (P14.gen); every
//                              dead-node child runs the stock LinkChild and AddStopNodeIfRequired, which must link and
//                              add nothing (P14.PF7, P14.PF7nodes counts dead nodes).
//   VP64_SPEED_P14_SPOIL=n     negative control for the verify run: the n-th check of each row is reported wrong.
//   VP64_SPEED_P14_SPOIL_EVERY=n  negative control for the identity job, no verify: every n-th deferred fill is skipped
//                              and every n-th live node is treated as dead.
// Design, exactness, the statics list and the results: research/08-performance/speedup-second-tier-plan.md, the P14
// section (c5-64bit-patch).
#pragma once
#ifndef VP64_SPEED_P14_H
#define VP64_SPEED_P14_H

// a spoiled check or decision (negative controls only; false in every other build)
#if defined(VP64_SPEED_P14_SPOIL_EVERY)
#define VP64_P14_SPOIL(item) VP64_SPEED_SPOIL_EVERY(item, VP64_SPEED_P14_SPOIL_EVERY)
#elif defined(VP64_SPEED_P14_SPOIL)
#define VP64_P14_SPOIL(item) VP64_SPEED_SPOIL_NOW(item, VP64_SPEED_P14_SPOIL)
#else
#define VP64_P14_SPOIL(item) false
#endif

#endif // VP64_SPEED_P14_H
