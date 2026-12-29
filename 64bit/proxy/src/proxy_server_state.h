// proxy_server_state.h - what the proxy can say about a server that lives and does not answer (ticket 5792, fork #116;
// research/03-dll-engine-boundary/proxy-design.md 45). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Asked once, by the thread whose wait has run out, before the error report is written. Nothing is asked of the server:
// the process handle, the ipc section (the heartbeat, each channel's last messages) and the server's wait note
// (vp_wait_note.h) are read. The lines say where each side waited. They never say which side is at fault.
// Toolchain: the proxy's (clang-cl -m32, VC9 headers). The text functions are pure; Collect needs the endpoint.
#pragma once
// The STL layout must match the other proxy TUs (see proxy_rt_logic.h).
#if defined(_MSC_VER) && !defined(_SECURE_SCL)
#define _SECURE_SCL 0
#endif
#if defined(_MSC_VER) && !defined(_HAS_ITERATOR_DEBUGGING)
#define _HAS_ITERATOR_DEBUGGING 0
#endif
#include "vp_wait_note.h"
#include <string>
#include <vector>

namespace ProxyServerState
{
enum Heart
{
	kHeartUnknown = 0,
	kHeartRuns,   // the server's monitor thread counted on while this process looked
	kHeartStill   // it did not for kHeartLookMs: the whole process stands still (suspended, say)
};
enum
{
	kHeartLookMs = 1000,
	kClockExtraS = 60  // a raise this much older than the limit was in a sleep of the computer too
};

struct Message
{
	uint32_t kind;       // vpipc MsgKind: 0 none, 1 call, 2 return, 3 and 4 pieces of a long one
	std::string method;
	Message() : kind(0) {}
};
struct Facts
{
	unsigned long pid;
	Heart heart;
	unsigned long limitMs;  // the limit that ended the wait; 0 = the wait was not the proxy's (the composite's)
	int channel;            // the channel of the failed call, -1 none
	uint32_t now;           // GetTickCount
	vpwn::Seen note[vpwn::kSlots];
	bool haveMessages;
	Message server[vpwn::kSlots], game[vpwn::kSlots];  // each channel's last message of either side
	Facts();
};

const char* ChannelName(int channel);  // "ui", "core", "aux", "?"
// The report's lines, one each (report.txt [failure], vpproxy.log).
std::vector<std::string> Lines(const Facts& f);
// Whether a save was being written: 1 (a channel says so), 0 (every channel says no), -1 (unknown).
int Saving(const Facts& f);
// "10 minutes", "90 seconds", "3 seconds".
std::string Span(unsigned long ms);
// The player's words after the summary's first sentence, one line: how long, and which save to load.
std::string Advice(unsigned long limitMs, int saving);
}  // namespace ProxyServerState
