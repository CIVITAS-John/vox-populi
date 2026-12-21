// test_active_team.cpp - what the server sends to the EXE when the active player changes (server/src/remote/srv_active_team.h,
// ticket 5762, fork #112: no bridges after a seat change). Written 2026-12-18 for this repository (GPL-3.0-or-later).
// Built and run by run_active_team_test.py: stand-in DLL objects (standins.gen.h: every method a test does not model
// reports itself through StandHit, so a call outside the getters named here is a failure) and a recording EXE side.
// Exit 0 when every check passed, 1 otherwise. -DACTIVE_TEAM_OLD runs the same checks against the behaviour before the
// ticket (the call forwarded and nothing else): the runner expects exactly the bridge checks to fail there.
#include "srv_active_team.h"
#include "standins.gen.h"
#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>

static int g_pass = 0, g_fail = 0;
static const char* g_test = "";
#define CHECK(cond)                                                                                                   \
	do                                                                                                                \
	{                                                                                                                 \
		if (cond) ++g_pass;                                                                                           \
		else { ++g_fail; printf("FAIL %s: %s (line %d)\n", g_test, #cond, __LINE__); }                                \
	} while (0)

static std::vector<std::string> g_calls;   // what the EXE received, in order
static int g_hits = 0;                     // stand-in methods called that no test models
static int g_live = 0;                     // wrappers handed out and not destroyed
static int g_liveAtSend = 0;               // the most wrappers alive while a call crossed
static bool g_suppress = false;            // the thread's lock-suppression flag
static int g_suppressedAtSend = 0;
static int g_wouldWait = 0;                // a wrapper took or released the lock while another thread held it
static CRITICAL_SECTION g_csCore;          // the server's game-core lock

void StandHit(const char* szMethod) { ++g_hits; printf("HIT %s\n", szMethod); }

// what the DLL's wrapper of the game does through the server's GetGameCoreLock / ReleaseGameCoreLock
static void WrapperLock()
{
	if (g_suppress) return;
	if (TryEnterCriticalSection(&g_csCore)) LeaveCriticalSection(&g_csCore);
	else ++g_wouldWait;
}

struct Team : Stand_ICvTeam1
{
	bool bridge = false;
	int era = 0;
	bool IsBridgeBuilding() const override { return bridge; }
	EraTypes GetCurrentEra() const override { return (EraTypes)era; }
	void Destroy() override { --g_live; }
};
static Team g_teams[64];

struct Game : Stand_ICvGame1
{
	int activePlayer = 0, activeTeam = 0;
	PlayerTypes GetActivePlayer() override { return (PlayerTypes)activePlayer; }
	TeamTypes GetActiveTeam() override { return (TeamTypes)activeTeam; }
	void Destroy() override { WrapperLock(); --g_live; }
};
static Game g_game;

struct Context : Stand_ICvGameContext1
{
	bool noGame = false, noTeam = false;
	std::vector<int> teamsAsked;
	ICvGame1* GetGame() override
	{
		if (noGame) return nullptr;
		WrapperLock();
		++g_live;
		return &g_game;
	}
	ICvTeam1* GetTeam(TeamTypes e) override
	{
		teamsAsked.push_back((int)e);
		if (noTeam || (int)e < 0 || (int)e > 63) return nullptr;   // the DLL itself would read outside its array below 0
		++g_live;
		return &g_teams[(int)e];
	}
	int GetLAST_BRIDGE_ART_ERA() const override { return 5; }   // the DLL's default: the Modern era
};
static Context g_context;

static void Crossed(const std::string& s)
{
	g_calls.push_back(s);
	if (g_live > g_liveAtSend) g_liveAtSend = g_live;
	if (g_suppress) ++g_suppressedAtSend;
}

static void Publish(ICvGameContext1* pCtx, int iNew, int iOld)
{
	auto publish = [](PlayerTypes a, PlayerTypes b)
	{ Crossed("active " + std::to_string((int)a) + " " + std::to_string((int)b)); };
	auto bridge = [](bool b, unsigned char s)
	{ Crossed(std::string("bridge ") + (b ? "true " : "false ") + std::to_string((int)s)); };
#ifdef ACTIVE_TEAM_OLD
	(void)pCtx;
	(void)bridge;
	publish((PlayerTypes)iNew, (PlayerTypes)iOld);
#else
	SrvRemote::ForwardActivePlayer(pCtx, (PlayerTypes)iNew, (PlayerTypes)iOld, g_suppress, publish, bridge);
#endif
}

static void Fresh(const char* szTest)
{
	g_test = szTest;
	g_calls.clear();
	g_hits = g_live = g_liveAtSend = g_suppressedAtSend = g_wouldWait = 0;
	g_suppress = false;
	for (Team& t : g_teams) { t.bridge = false; t.era = 0; }
	g_game.activePlayer = g_game.activeTeam = 0;
	g_context.noGame = g_context.noTeam = false;
	g_context.teamsAsked.clear();
}

// true for every case: only modelled getters, everything released, nothing held while a call crosses, the flag put back
static void Clean(bool bFlag = false)
{
	CHECK(g_hits == 0);
	CHECK(g_live == 0);
	CHECK(g_liveAtSend == 0);
	CHECK(g_suppress == bFlag);
	CHECK(g_suppressedAtSend == (bFlag ? (int)g_calls.size() : 0));
	CHECK(g_wouldWait == 0);
}

typedef std::vector<std::string> Calls;

static void Seat(int iPlayer, int iTeam, bool bBridge, int iEra)
{
	g_game.activePlayer = iPlayer;   // CvGame::setActivePlayer stores the new player before it publishes
	g_game.activeTeam = iTeam;
	if (iTeam >= 0) { g_teams[iTeam].bridge = bBridge; g_teams[iTeam].era = iEra; }
}

int main()
{
	InitializeCriticalSection(&g_csCore);

	Fresh("with-technology");   // a team number that differs from the player's, and the old team without it
	Seat(3, 7, true, 2);
	Publish(&g_context, 3, 0);
	CHECK((g_calls == Calls{"active 3 0", "bridge true 0"}));
	Clean();

	struct E { int era; const char* sent; } eras[] = {{0, "bridge true 0"}, {4, "bridge true 0"}, {5, "bridge true 1"},
	                                                  {7, "bridge true 1"}};
	for (const E& e : eras)
	{
		Fresh("style-of-the-era");
		Seat(1, 1, true, e.era);
		Publish(&g_context, 1, 2);
		CHECK((g_calls == Calls{"active 1 2", e.sent}));
		Clean();
	}

	Fresh("without-technology");   // the old player's team has it: not asked, nothing taken away
	g_teams[0].bridge = true;
	Seat(4, 4, false, 6);
	Publish(&g_context, 4, 0);
	CHECK((g_calls == Calls{"active 4 0"}));
	CHECK(g_context.teamsAsked != std::vector<int>{0});
	Clean();

	Fresh("observer-and-back");   // a late save: the observer's team knows nothing, the player's team everything
	Seat(21, 21, false, 0);
	Publish(&g_context, 21, 0);
	CHECK((g_calls == Calls{"active 21 0"}));
	Seat(0, 0, true, 6);
	Publish(&g_context, 0, 21);
	CHECK((g_calls == Calls{"active 21 0", "active 0 21", "bridge true 1"}));
	Clean();

	Fresh("first-player-of-a-game");   // from nobody (-1) to a player
	Seat(0, 0, true, 1);
	Publish(&g_context, 0, -1);
	CHECK((g_calls == Calls{"active 0 -1", "bridge true 0"}));
	Clean();

	Fresh("to-nobody");
	g_teams[0].bridge = true;
	Seat(-1, -1, false, 0);
	Publish(&g_context, -1, 0);
	CHECK((g_calls == Calls{"active -1 0"}));
	CHECK(g_context.teamsAsked.empty());
	Clean();

	Fresh("player-without-a-team");   // GetTeam must not be asked for -1
	Seat(2, -1, false, 0);
	Publish(&g_context, 2, 0);
	CHECK((g_calls == Calls{"active 2 0"}));
	CHECK(g_context.teamsAsked.empty());
	Clean();

	Fresh("same-player-again");
	Seat(2, 2, true, 3);
	Publish(&g_context, 2, 2);
	CHECK((g_calls == Calls{"active 2 2"}));
	Clean();

	Fresh("the-game-names-another-player");
	Seat(5, 5, true, 3);
	Publish(&g_context, 2, 0);
	CHECK((g_calls == Calls{"active 2 0"}));
	CHECK(g_context.teamsAsked.empty());
	Clean();

	Fresh("no-context");
	Seat(1, 1, true, 3);
	Publish(nullptr, 1, 0);
	CHECK((g_calls == Calls{"active 1 0"}));
	Clean();

	Fresh("no-game");
	Seat(1, 1, true, 3);
	g_context.noGame = true;
	Publish(&g_context, 1, 0);
	CHECK((g_calls == Calls{"active 1 0"}));
	Clean();

	Fresh("no-team-object");
	Seat(1, 1, true, 3);
	g_context.noTeam = true;
	Publish(&g_context, 1, 0);
	CHECK((g_calls == Calls{"active 1 0"}));
	Clean();

	Fresh("flag-already-set");   // a caller that has the lock calls suppressed keeps them so
	g_suppress = true;
	Seat(1, 1, true, 3);
	Publish(&g_context, 1, 0);
	CHECK((g_calls == Calls{"active 1 0", "bridge true 0"}));
	Clean(true);

	// another thread holds the game-core lock for the whole call (the AI's turn while the player leaves observer mode)
	Fresh("lock-held-elsewhere");
	{
		static HANDLE s_held = CreateEventA(NULL, TRUE, FALSE, NULL), s_go = CreateEventA(NULL, TRUE, FALSE, NULL);
		HANDLE h = CreateThread(NULL, 0, [](void*) -> DWORD
		{
			EnterCriticalSection(&g_csCore);
			SetEvent(s_held);
			WaitForSingleObject(s_go, 10000);
			LeaveCriticalSection(&g_csCore);
			return 0;
		}, NULL, 0, NULL);
		CHECK(WaitForSingleObject(s_held, 10000) == WAIT_OBJECT_0);
		WrapperLock();
		CHECK(g_wouldWait == 1);   // the stand-in does see the other thread's lock
		g_wouldWait = 0;
		Seat(1, 1, true, 3);
		Publish(&g_context, 1, 0);
		SetEvent(s_go);
		WaitForSingleObject(h, 10000);
		CHECK((g_calls == Calls{"active 1 0", "bridge true 0"}));
		Clean();
	}

	printf("test_active_team: %d checks passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
