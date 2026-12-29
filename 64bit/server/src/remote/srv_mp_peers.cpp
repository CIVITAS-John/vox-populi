// srv_mp_peers.cpp - ticket 6046 (epic 5393): which players of a network game run this same VP64 build. The rule, the
// carrier and the words: srv_mp_peers.h.
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SRV_MP_PEERS_OFFLINE
#include "srv_remote.h"
#include "srv_remote_sync.h"
#include "srv_options.h"
#include "vp_ids.gen.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"   // only its VpSha256File is used here
#include "../../../proxy/include/vp_buildid.h"
#pragma clang diagnostic pop
#endif
#include "srv_mp_peers.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace SrvMpPeers
{
namespace
{
std::string Fmt(const char* fmt, ...)
{
	char sz[600];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(sz, sizeof(sz), fmt, ap);
	va_end(ap);
	return sz;
}

uint64_t Join(int32_t hi, int32_t lo) { return (uint64_t)(uint32_t)hi << 32 | (uint32_t)lo; }

bool IsSha(const char* s)
{
	if(!s || strlen(s) != 64)
		return false;
	return strspn(s, "0123456789abcdef") == 64;
}
}  // namespace

uint64_t BuildOf(const char* szExeSha, const char* szDllSha)
{
	if(!IsSha(szExeSha) || !IsSha(szDllSha))
		return 0;
	uint64_t h = 0xcbf29ce484222325ull;   // FNV-1a 64 over both texts
	const char* parts[2] = {szExeSha, szDllSha};
	for(int i = 0; i < 2; ++i)
		for(const char* p = parts[i]; *p; ++p)
			h = (h ^ (uint8_t)*p) * 0x100000001b3ull;
	return h ? h : 1;
}

void Peers::Reset()
{
	memset(m_theirBuild, 0, sizeof(m_theirBuild));
	memset(m_theirMask, 0, sizeof(m_theirMask));
	for(int p = 0; p < kMaxPlayers; ++p)
		m_since[p] = -1;
	m_held = m_humans = 0;
	m_turn = -1;
	m_me = -1;
	m_sends = 0;
	m_seen = m_loaded = m_due = m_ownBack = false;
}

void Peers::Forget(int p)
{
	if(Holds(p))
		m_due = true;   // the others learn that we do not hold it any more; its sender then announces again
	m_held &= ~(1ull << p);
	m_theirBuild[p] = m_theirMask[p] = 0;
	m_since[p] = m_turn;
}

void Peers::Observe(int turn, int elapsed, int me, uint64_t humans)
{
	m_turn = turn;
	if(!m_seen)
	{
		m_seen = true;
		m_due = true;
		const bool fromStart = !m_loaded && elapsed == 0;
		for(int p = 0; p < kMaxPlayers; ++p)
			m_since[p] = fromStart ? -1 : turn;
	}
	else
		for(int p = 0; p < kMaxPlayers; ++p)
		{
			const bool was = IsHuman(p), is = ((humans >> p) & 1) != 0;
			if(was && !is)
				Forget(p);             // left, or taken over by the AI
			else if(!was && is)
				m_since[p] = turn;     // joined: its announcement may be here already
		}
	if(me != m_me && m_me >= 0)
		m_due = true;
	m_me = me;
	m_humans = humans;
}

void Peers::Disconnected(int player)
{
	if(player >= 0 && player < kMaxPlayers && player != m_me)
		Forget(player);
}

bool Peers::OnWords(int player, const int32_t w[kWords])
{
	if(((uint32_t)w[0] >> 16) != kMagic)
		return false;
	if(player < 0 || player >= kMaxPlayers)
		return true;   // ours by its magic, but of nobody we can name
	const bool format = (((uint32_t)w[0] >> 8) & 0xFFu) == kFormat;
	if(player == m_me)
	{
		m_ownBack = format && Join(w[1], w[2]) == m_build;
		return true;
	}
	if(!Holds(player))
		m_due = true;
	m_held |= 1ull << player;
	m_theirBuild[player] = format ? Join(w[1], w[2]) : 0;   // another format is another build
	m_theirMask[player] = format ? Join(w[3], w[4]) : 0;
	// it does not hold ours: again (another format's mask cannot be read: no answer, or two builds could go on for ever)
	if(format && m_me >= 0 && !((m_theirMask[player] >> m_me) & 1))
		m_due = true;
	return true;
}

bool Peers::TakeSend(int32_t w[kWords])
{
	if(!m_due || !m_seen || m_me < 0 || m_me >= kMaxPlayers || m_build == 0 || m_sends >= kMaxSends)
		return false;
	m_due = false;
	++m_sends;
	w[0] = (int32_t)(kMagic << 16 | kFormat << 8);
	w[1] = (int32_t)(uint32_t)(m_build >> 32);
	w[2] = (int32_t)(uint32_t)m_build;
	w[3] = (int32_t)(uint32_t)(m_held >> 32);
	w[4] = (int32_t)(uint32_t)m_held;
	return true;
}

std::string Peers::NotArmed() const
{
	if(m_build == 0)
		return "this server could not read its own build";
	if(!m_seen || m_me < 0 || m_me >= kMaxPlayers)
		return "the game has not started yet";
	std::string s;
	for(int p = 0; p < kMaxPlayers; ++p)
	{
		if(p == m_me || !IsHuman(p))
			continue;
		const char* why = !Holds(p) ? "has not announced a VP64 build with the sync check on"
		                  : !Same(p) ? "has another VP64 build"
		                  : !((m_theirMask[p] >> m_me) & 1) ? "has not confirmed our announcement yet"
		                                                    : NULL;
		if(why)
			s += Fmt("%splayer %d %s", s.empty() ? "" : "; ", p, why);
	}
	return s;
}

Verdict Peers::Judge(int owner, std::string* why) const
{
	if(!m_seen)
	{
		*why = "the players of this game are not known yet (before its first Update)";
		return kDrop;
	}
	if(owner >= 0 && owner == m_me)
		return kServe;   // our own check, should the EXE hand it back to its sender
	if(IsHuman(owner))
	{
		if(Same(owner))
			return kServe;
		const char* what = Holds(owner) ? "has another VP64 build" : "has not announced a VP64 build with the sync check on";
		const int since = m_since[owner];
		if(since >= 0 && m_turn - since < kGraceTurns)
		{
			*why = Fmt("player %d %s; we did not see their start, so this is no stop yet (turn %d, since turn %d)", owner,
			           what, m_turn, since);
			return kDrop;
		}
		*why = Fmt("player %d sent a sync check and %s", owner, what);
		return kStop;
	}
	for(int p = 0; p < kMaxPlayers; ++p)
		if(p != m_me && IsHuman(p) && !Same(p))
		{
			*why = Fmt("the sender is not known (a plot, or an object of player %d) and player %d has not announced this "
			           "build",
			           owner, p);
			return kDrop;
		}
	return kServe;
}

#ifndef SRV_MP_PEERS_OFFLINE
namespace
{
SRWLOCK s_lock = SRWLOCK_INIT;   // the messages come on the ui channel, the Updates on the core channel
Peers s_peers;
uint64_t s_uConnected = 0;       // the humans seen connected at the last turn change
int s_iConnTurn = -1;
bool s_bHashed = false, s_bOwnLogged = false;
std::string s_strState;          // the last ARMED / not armed line
volatile LONG s_lDrops = 0, s_lLeftOut = 0;

struct Lock
{
	Lock() { AcquireSRWLockExclusive(&s_lock); }
	~Lock() { ReleaseSRWLockExclusive(&s_lock); }
};

// The build of this server's EXE file and of the DLL whose code the context belongs to.
uint64_t ReadBuild(ICvGameContext1* pContext)
{
	wchar_t exe[MAX_PATH * 2] = {0}, dll[MAX_PATH * 2] = {0};
	const DWORD cap = MAX_PATH * 2;
	HMODULE h = NULL;
	const void* code = **reinterpret_cast<void***>(pContext);   // the first slot of its vtable
	if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                       reinterpret_cast<const wchar_t*>(code), &h))
		h = NULL;
	const DWORD nExe = GetModuleFileNameW(NULL, exe, cap);
	const DWORD nDll = h ? GetModuleFileNameW(h, dll, cap) : 0;
	char exeSha[96] = {0}, dllSha[96] = {0};
	if(nExe && nExe < cap)
		VpSha256File(exe, exeSha, sizeof(exeSha));
	if(nDll && nDll < cap)
		VpSha256File(dll, dllSha, sizeof(dllSha));
	const uint64_t build = BuildOf(exeSha, dllSha);
	if(build)
		SrvLog("remote: multiplayer: peer check: this build is %016llx (server %.12s, DLL %.12s; ticket 6046)",
		       (unsigned long long)build, exeSha, dllSha);
	else
		SrvLog("remote: LOUD: multiplayer: peer check: no build id (server \"%s\", DLL \"%s\"): nothing is announced and no "
		       "sync check is sent (ticket 6046)",
		       exeSha, dllSha);
	return build;
}

int OwnerOf(int kind, const void* self)
{
	void* p = const_cast<void*>(self);
	switch(kind)
	{
	case SrvRemoteSync::kUnit: return (int)static_cast<ICvUnit2*>(p)->GetOwner();
	case SrvRemoteSync::kCity: return (int)static_cast<ICvCity1*>(p)->GetOwner();
	case SrvRemoteSync::kPlayer: return (int)static_cast<ICvPlayer3*>(p)->GetID();
	}
	return -1;   // a plot: every machine sends plots
}
}  // namespace

bool OptionOn() { return SrvOptions().SyncCheck() != 0; }

bool OnEngineCall(uint32_t method, const vpipc::Reader& args)
{
	switch(method)
	{
	case kM_ICvGame2_Uninit:
	case kM_ICvGame2_Read:
	{
		if(!SrvRemoteSync::On())
			return false;
		Lock lock;
		s_peers.Reset();
		s_uConnected = 0;
		s_iConnTurn = -1;
		s_strState.clear();
		s_bOwnLogged = false;
		if(method == kM_ICvGame2_Read)
			s_peers.NoteLoaded();
		return false;
	}
	case kM_ICvNetMessageHandler3_ResponseMoveGreatWorks:
	{
		if(!SrvRemoteSync::On())
			return false;
		vpipc::Reader r = args;
		r.handle();
		const int player = r.i32();
		int32_t w[kWords];
		for(int i = 0; i < kWords; ++i)
			w[i] = r.i32();
		const int32_t code = r.i32();
		if(!r.ok() || code != kCode)
			return false;
		Lock lock;
		if(!s_peers.OnWords(player, w))
			return false;
		SrvLog("remote: multiplayer: peer check: announcement of player %d: build %08x%08x, holds %08x%08x%s (ticket 6046)",
		       player, (unsigned)w[1], (unsigned)w[2], (unsigned)w[3], (unsigned)w[4],
		       player == s_peers.Me() ? " (our own)" : "");
		return true;
	}
	default:
		return false;
	}
}

void AtUpdate(ICvGameContext1* pContext, ICvGame1* pGame, int iTurn)
{
	if(!SrvRemoteSync::On() || !pContext || !pGame || !pGame->IsNetworkMultiPlayer() || !pGame->IsFinalInitialized())
		return;
	ICvEngineUtility1* pEu = SrvRemote::EngineUtility();
	if(!pEu)
		return;
	if(!s_bHashed)
	{
		s_bHashed = true;
		const uint64_t build = ReadBuild(pContext);
		Lock lock;
		s_peers.SetBuild(build);
	}
	const int me = (int)pGame->GetActivePlayer();
	uint64_t humans = 0;
	for(int p = 0; p < MAX_PLAYERS && p < kMaxPlayers; ++p)
	{
		ICvPlayer1* pPlayer = pGame->GetPlayer((PlayerTypes)p);
		if(!pPlayer)
			continue;
		if(pPlayer->IsHuman())
			humans |= 1ull << p;
		pPlayer->Destroy();
	}
	// who is connected: asked of the EXE once per turn change, outside the lock
	uint64_t connected = s_uConnected;
	if(iTurn != s_iConnTurn)
	{
		connected = 0;
		for(int p = 0; p < kMaxPlayers; ++p)
			if(((humans >> p) & 1) && p != me && pEu->IsPlayerConnected((PlayerTypes)p))
				connected |= 1ull << p;
	}
	int32_t w[kWords];
	bool send = false;
	std::string state;
	{
		Lock lock;
		s_peers.Observe(iTurn, pGame->GetElapsedGameTurns(), me, humans);
		for(int p = 0; p < kMaxPlayers; ++p)
			if(((s_uConnected & ~connected) >> p) & 1)
				s_peers.Disconnected(p);
		s_uConnected = connected;
		s_iConnTurn = iTurn;
		send = s_peers.TakeSend(w);
		const std::string why = s_peers.NotArmed();
		state = why.empty() ? Fmt("ARMED: players %08x%08x all run build %016llx: sync checks are sent",
		                          (unsigned)(humans >> 32), (unsigned)humans, (unsigned long long)s_peers.Build())
		                    : "not armed, no sync check is sent: " + why;
		if(state == s_strState)
			state.clear();
		else
			s_strState = state;
		if(!s_bOwnLogged && s_peers.OwnCameBack())
		{
			s_bOwnLogged = true;
			SrvLog("remote: multiplayer: peer check: our own announcement came back unchanged (ticket 6046)");
		}
	}
	if(!state.empty())
		SrvRemote::Report("multiplayer: peer check: turn %d: %s (ticket 6046)", iTurn, state.c_str());
	if(send)
		pEu->sendMoveGreatWorks((PlayerTypes)me, w[0], w[1], w[2], w[3], w[4], kCode);
}

bool MaySend()
{
	Lock lock;
	if(s_peers.NotArmed().empty())
		return true;
	if(InterlockedIncrement(&s_lLeftOut) == 1)
		SrvLog("remote: multiplayer: peer check: a sync check of the DLL was left out: %s (the first; ticket 6046)",
		       s_peers.NotArmed().c_str());
	return false;
}

Verdict Judge(int kind, const void* self)
{
	const int owner = OwnerOf(kind, self);
	std::string why;
	Verdict v;
	{
		Lock lock;
		v = s_peers.Judge(owner, &why);
	}
	if(v == kStop)
		SrvRemote::Report("multiplayer: peer check: %s: the game ends with R2's message (ticket 6046)", why.c_str());
	else if(v == kDrop && InterlockedIncrement(&s_lDrops) <= 50)
		SrvLog("remote: LOUD: multiplayer: peer check: a %s sync check is neither compared nor applied: %s (the first 50; "
		       "ticket 6046)",
		       SrvRemoteSync::KindName((SrvRemoteSync::Kind)kind), why.c_str());
	return v;
}
#endif
}  // namespace SrvMpPeers
