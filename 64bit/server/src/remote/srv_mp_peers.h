// srv_mp_peers.h - ticket 6046 (epic 5393; D437, D438): the peer check of the multiplayer out-of-sync check (R1).
// Only with the sync check's switch on (SrvRemoteSync::On(): server.cfg mp_sync_send); off: nothing is sent, noted or
// checked and every path is as before this ticket.
//
// THE RULE (MC-B and lead-5393, 2026-12-23). In a network game each VP64 server announces its build to the others.
// ARMED = every other human player has announced this same build AND confirms holding our announcement. Sync checks are
// sent only while armed. A received check is judged by its sender, not by whether we are armed (an armed sender knows
// that everybody has its build):
//   kServe  the sender has announced this build: the DLL's own compare and apply, as in ticket 5439
//   kDrop   the sender is not known (plots; an AI's objects, sent by the host) while somebody has not announced this
//           build, or a player whose start we did not see (a late join, a loaded save, a reconnect) has not announced
//           yet: the EXE is told "equal" without a compare (SrvRemoteSync::EncodeRecvSkip), so nothing is applied
//   kStop   a human who has not announced this build sent a check: R2's stop (ticket 5367), as without the switch
//
// THE CARRIER: the DLL's own message sendMoveGreatWorks with a last argument no VP DLL uses. VP routes its extension
// messages through it (CvDllNetMessageExt.cpp Process::ResponseMoveGreatWorks): a last argument of 999 or more that has
// no case returns true and changes nothing, so a player without the patch is not touched. NOT a player option:
// CvPlayer::setOption stores an unknown key in m_aOptions, which is synced and saved. The five words in front of it:
//   0  kMagic << 16 | kFormat << 8     1, 2  the build (64 bits)     3, 4  the players whose announcements we hold
// An announcement goes out at a game's start, when the held players change, and as the answer to one whose sender does
// not hold ours; nothing else, so it ends by itself (kMaxSends is the last guard).
//
// Peers is pure (no DLL, no runtime): SRV_MP_PEERS_OFFLINE builds only it (server/tests/mp/peers/).
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string>
#include "vpipc/marshal.h"

class ICvGameContext1;
class ICvGame1;

namespace SrvMpPeers
{
const int kMaxPlayers = 64;              // the mask's bits; the DLL's MAX_PLAYERS is not larger
const int kWords = 5;
const int32_t kCode = 0x56503634;        // "VP64" as sendMoveGreatWorks' last argument (VP's own are 999 to 1018)
const uint32_t kMagic = 0x5043u;
const uint32_t kFormat = 1u;
const int kGraceTurns = 2;               // turn changes a player whose start we did not see may take to announce
const int kMaxSends = 500;               // announcements of one game; past it none is sent any more

enum Verdict
{
	kServe,
	kDrop,
	kStop
};

// The build two players must share: from the SHA-256 (64 hex digits) of the server's EXE file and of the game DLL file.
// Equal files give the same value wherever they are installed; the 22- and the 43-civilization DLL, a hotfix and a
// second build of one source give different ones. A change in the proxy alone does not show. 0: a hash is missing.
uint64_t BuildOf(const char* szExeSha, const char* szDllSha);

struct PeersState;   // the host test reads the table through it
class Peers
{
	friend struct PeersState;

public:
	Peers() : m_build(0) { Reset(); }
	void SetBuild(uint64_t build) { m_build = build; }
	uint64_t Build() const { return m_build; }
	// A new game or a load begins: every announcement is forgotten. loaded: the game comes from a save or a host's game
	// in progress (nobody's start was seen).
	void Reset();
	void NoteLoaded() { m_loaded = true; }
	// Once per Update: the game turn, our own player and the human slots (bit p). elapsed: the game's elapsed turns, used
	// at the first call of a game.
	void Observe(int turn, int elapsed, int me, uint64_t humans);
	void Disconnected(int player);       // the player's announcement is forgotten; it has to announce again
	// An announcement of `player` came in; false: the words are not one (the caller hands the message to the DLL).
	bool OnWords(int player, const int32_t words[kWords]);
	// True once per due announcement, with its words.
	bool TakeSend(int32_t words[kWords]);
	// "" when armed, else why not (one line).
	std::string NotArmed() const;
	// owner: the human owner of the object the check is about, -1 when the sender is not known.
	Verdict Judge(int owner, std::string* why) const;
	bool IsHuman(int p) const { return p >= 0 && p < kMaxPlayers && ((m_humans >> p) & 1) != 0; }
	bool Holds(int p) const { return p >= 0 && p < kMaxPlayers && ((m_held >> p) & 1) != 0; }
	uint64_t Humans() const { return m_humans; }
	int Me() const { return m_me; }
	bool OwnCameBack() const { return m_ownBack; }
	int Sends() const { return m_sends; }

private:
	void Forget(int p);
	bool Same(int p) const { return Holds(p) && m_build != 0 && m_theirBuild[p] == m_build; }
	uint64_t m_build;
	uint64_t m_theirBuild[kMaxPlayers];
	uint64_t m_theirMask[kMaxPlayers];
	int m_since[kMaxPlayers];            // the turn the player was first seen human or was forgotten; -1: from the start
	uint64_t m_held, m_humans;
	int m_turn, m_me, m_sends;
	bool m_seen, m_loaded, m_due, m_ownBack;
};

#ifndef SRV_MP_PEERS_OFFLINE
// ---- the server's side (all of it does nothing with the switch off) ----
// [Multiplayer] SyncCheck of the options file, the start's value: SrvRemoteSync::On() asks it when server.cfg has no
// mp_sync_send line.
bool OptionOn();
// OnCall, before the generated dispatch: a new game or a load, and an announcement (true: it is one, the DLL does not
// get the message). args is not advanced.
bool OnEngineCall(uint32_t method, const vpipc::Reader& args);
// LeaveUpdate, on the DLL's thread inside the served ICvGame1::Update: the players, the ARMED line, the announcement.
void AtUpdate(ICvGameContext1* pContext, ICvGame1* pGame, int iTurn);
// SrvRemoteSync::Send: whether the DLL's sync check may go out now. false: it is left out quietly.
bool MaySend();
// SrvRemoteSync::Recv: kind is SrvRemoteSync::Kind, self the object of the check. Logs a stop and a drop itself.
Verdict Judge(int kind, const void* self);
#endif
}  // namespace SrvMpPeers
