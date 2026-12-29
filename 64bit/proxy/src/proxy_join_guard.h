// proxy_join_guard.h - ticket 5836 (K83, MP12; D118, D398): the joiner of a multiplayer game whose host does not run
// this DLL (a host on the base game) is told so, and never plays on silently into a different game.
//
// What happens (research/03-dll-engine-boundary/upstream-13894-mp-mods-menu.md 4.2 and 4.3): the host's settings (the net
// init info) reach the joiner twice: when it enters the room, and when the host starts the game, before the map is
// made. The EXE's handler calls ICvNetInitInfo1::Read and drops its answer, then Commit. The base game's DLL writes
// other fields at the end, so the DLL's length guard sees a table length that cannot be; since 5836 Read then answers
// false (it answered true for every input before). These hooks read that answer:
//   in the room       the patch's popup once per hit (the stage multiplayer-host, code base-game-host); the game stays
//                     open: the player leaves the room and may join another one
//   the game started  the report and the popup, then the end of the game (exit code 3), as a mixed lobby's stop
// "Started" is the DLL's own CvPreGame::gameStarted(), asked after a refused Read (the joiner's launch has begun: the
// EXE set it before the host's settings came) and after that object's Commit (the host's own flag). A good Read costs
// nothing more than before.
//
// The decisions are in Core (no runtime, no DLL header: proxy/tests/join_guard/join_guard_unit.cpp).
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace ProxyJoinGuard
{
// What the core asks and does; the product's is in proxy_join_guard.cpp
class Env
{
public:
	virtual ~Env() {}
	virtual bool ServerAnswers() = 0;   // false = the answer of a call is a default, not the DLL's
	virtual bool GameStarted() = 0;     // CvPreGame::gameStarted()
	virtual bool PopupOpen() = 0;       // a popup of this patch is still open on the desktop
	virtual unsigned long Ticks() = 0;  // ms
	virtual void Log(const char* line) = 0;
	virtual void Popup() = 0;           // the report and the popup; returns, the game goes on
	virtual void Stop() = 0;            // the report, the popup and the end of the game; the product's never returns
};

class Core
{
public:
	Core() : m_refused(false), m_shown(false), m_shownAt(0) {}
	void OnRead(Env& env, bool answer);
	void OnCommit(Env& env);

private:
	bool m_refused;           // the last Read was refused and its Commit has not come (the EXE takes a new wrapper of
	                          // the same object for each call, so the order is the key, not the handle)
	bool m_shown;             // a popup was started, at m_shownAt: the next one waits kAgainMs
	unsigned long m_shownAt;
};

// A second hit this soon after a popup's start raises no second one (its window may not be up yet)
const unsigned long kAgainMs = 5000;
}  // namespace ProxyJoinGuard
