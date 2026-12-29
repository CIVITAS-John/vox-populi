// join_guard_unit.cpp - offline test of the decisions of proxy/src/proxy_join_guard.cpp (ticket 5836), built with
// VP_JOIN_GUARD_OFFLINE: the core only, a recording Env, no window, no process. Built and run by test_join_guard.py.
//
//     join_guard_unit.exe [--expect-fail] [-v]
//
// --expect-fail adds one wrong expectation (exit 1, one "FAIL line", the summary one short).
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#include "proxy_join_guard.h"

#include <stdio.h>
#include <string.h>
#include <string>

namespace
{
int g_checks = 0, g_failed = 0;
bool g_verbose = false;
void EQ(const std::string& got, const std::string& want, const char* what)
{
	++g_checks;
	if (got != want)
	{
		++g_failed;
		printf("FAIL line: %s: want \"%s\", got \"%s\"\n", what, want.c_str(), got.c_str());
	}
	else if (g_verbose)
		printf("ok   %s\n", what);
}

// P = the popup, S = the stop, l = a log line
struct Rec : public ProxyJoinGuard::Env
{
	bool answers, started, open;
	unsigned long ticks;
	std::string did;
	Rec() : answers(true), started(false), open(false), ticks(1000000) {}
	bool ServerAnswers() { return answers; }
	bool GameStarted() { return started; }
	bool PopupOpen() { return open; }
	unsigned long Ticks() { return ticks; }
	void Log(const char* line) { did += strstr(line, "LOUD") ? "l" : "?"; }
	void Popup() { did += "P"; }
	void Stop() { did += "S"; }
	std::string Take()
	{
		std::string t = did;
		did.clear();
		return t;
	}
};
}  // namespace

int main(int argc, char** argv)
{
	bool expectFail = false;
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-v")) g_verbose = true;
		if (!strcmp(argv[i], "--expect-fail")) expectFail = true;
	}
	using ProxyJoinGuard::Core;
	{
		Rec e;
		Core c;
		c.OnRead(e, true);
		c.OnCommit(e);
		e.started = true;
		c.OnRead(e, true);
		c.OnCommit(e);
		c.OnCommit(e);
		EQ(e.Take(), "", "a host on the same patch: nothing, in the room and at the start");
	}
	{
		Rec e;
		Core c;
		c.OnRead(e, false);
		EQ(e.Take(), "lP", "a base-game host, in the room: one line, the popup");
		c.OnCommit(e);
		EQ(e.Take(), "", "its Commit, the game not started: nothing more");
		e.open = true;
		e.ticks += 60000;
		c.OnRead(e, false);
		EQ(e.Take(), "l", "a second hit with that popup still open: the line, no second popup");
		e.started = true;
		c.OnRead(e, false);
		EQ(e.Take(), "lS", "the host starts the game, the popup still open: the stop");
	}
	{
		Rec e;
		Core c;
		c.OnRead(e, false);
		c.OnCommit(e);
		e.Take();
		e.ticks += ProxyJoinGuard::kAgainMs - 1;
		c.OnRead(e, false);
		EQ(e.Take(), "l", "a hit 4999 ms after the popup's start (its window may not be up): no second popup");
		e.ticks += 1;
		c.OnRead(e, false);
		EQ(e.Take(), "lP", "another room, 5000 ms later, the popup closed: the popup again");
		c.OnCommit(e);
		c.OnRead(e, true);
		c.OnCommit(e);
		e.started = true;
		c.OnRead(e, true);
		c.OnCommit(e);
		EQ(e.Take(), "", "then a room whose host runs the patch, and its start: nothing");
	}
	{
		Rec e;
		Core c;
		e.ticks = 0xFFFFFFF0ul;
		c.OnRead(e, false);
		e.Take();
		e.ticks = 0x10;   // the tick count wrapped
		c.OnRead(e, false);
		EQ(e.Take(), "l", "the tick count wraps between two hits: still no second popup");
	}
	{
		Rec e;
		Core c;
		c.OnRead(e, false);
		e.Take();
		e.started = true;   // Commit took the host's own "started" over
		c.OnCommit(e);
		EQ(e.Take(), "lS", "a started game of a base-game host: the stop after Commit");
		c.OnCommit(e);
		EQ(e.Take(), "", "a Commit with no refused Read before it: nothing");
	}
	{
		Rec e;
		Core c;
		c.OnRead(e, false);
		e.Take();
		c.OnRead(e, true);
		e.started = true;
		c.OnCommit(e);
		EQ(e.Take(), "", "a good Read clears the refused one: its Commit stops nothing");
	}
	{
		Rec e;
		Core c;
		e.answers = false;
		e.started = true;
		c.OnRead(e, false);
		c.OnCommit(e);
		EQ(e.Take(), "", "a server that is gone (the answer is a default): nothing, its own route reports");
		e.answers = true;
		e.started = false;
		c.OnRead(e, false);
		e.Take();
		e.answers = false;
		e.started = true;
		c.OnCommit(e);
		EQ(e.Take(), "", "the server goes between Read and Commit: nothing");
	}
	if (expectFail) EQ("x", "y", "deliberately wrong (--expect-fail)");
	printf("join_guard_unit: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
