// VP64SpeedOpenList.h: the marker of the open-list speed package, for the 64-bit out-of-process build.
// No file includes this header. The 64-bit build gives the DLL compile VP64_SPEED_OPENLIST when this file is in the
// source; the 32-bit build never defines it, so its DLL is the DLL without the package.
//
// The package (CvAStar.h and CvAStar.cpp, inside #if defined(VP64_SPEED_OPENLIST)): the path finder's open list is a
// binary heap of packed entries that carry the whole comparison (total cost, then the tie-break tail), so a compare
// reads no node. The comparison is a strict total order and every key change goes through UpdateOpenNode, so the heap
// pops the same node sequence as the stock heap, ties included. VP64_SPEED_OPENLIST_VERIFY runs the stock heap, plays
// its answer and checks the new heap beside it; VP64_SPEED_OPENLIST_SPOIL=<n> and _SPOIL_EVERY=<n> are the negative
// controls.
#pragma once
