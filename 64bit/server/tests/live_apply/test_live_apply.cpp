// test_live_apply.cpp - host test of server/src/srv_live_apply.cpp (ticket 5670 part S): the DLL thread's apply step of a
// live options change. No DLL, no game: the network question and the four consumers are fakes (SrvLiveApply::Hooks), so
// the dispatcher's choices are checked alone: only changed consumers are called; the values they act on (an extra's
// state with its category switch); the network hold of must-match options (and the safe side when the game type is not
// known); a held or retried change withdrawn; a retry until applied; a refusal not tried again; DeferAIDiplomacy at the
// first safe point of the next game turn; the log lines. Built and run by run_live_apply_test.py.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_live_apply.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static std::vector<std::string> g_log;
void SrvLog(const char* szFormat, ...)
{
	char sz[4096];
	va_list v;
	va_start(v, szFormat);
	vsnprintf(sz, sizeof(sz), szFormat, v);
	va_end(v);
	g_log.push_back(sz);
}

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                       \
	do                                                                 \
	{                                                                  \
		if(c)                                                          \
			++g_pass;                                                  \
		else                                                           \
		{                                                              \
			++g_fail;                                                  \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);        \
		}                                                              \
	} while(0)

static int LogCount(const char* part)
{
	int n = 0;
	for(size_t i = 0; i < g_log.size(); ++i)
		n += g_log[i].find(part) != std::string::npos ? 1 : 0;
	return n;
}

// ---- the fakes ----
static int g_network = 0, g_networkAsks = 0;
static int g_calls[SrvLiveApply::kConsumers];
static int g_lastValue[SrvLiveApply::kConsumers];
static SrvLiveApply::Result g_result[SrvLiveApply::kConsumers];
static int g_lastTurn = -99;
static int FakeNetwork(ICvGameContext1*)
{
	++g_networkAsks;
	return g_network;
}
static SrvLiveApply::Result FakeApply(SrvLiveApply::Consumer c, int value, const Vp64Opt::Options&, int turn, ICvGameContext1*,
                                      std::string* what)
{
	++g_calls[c];
	g_lastValue[c] = value;
	g_lastTurn = turn;
	*what = g_result[c] == SrvLiveApply::kApplied ? "fake applied" : (g_result[c] == SrvLiveApply::kRetry ? "fake busy" : "fake no export");
	return g_result[c];
}
static const SrvLiveApply::Hooks g_hooks = {FakeNetwork, FakeApply};
// server.exe's are in srv_live_apply_dll.cpp; this test never uses the production hooks
const SrvLiveApply::Hooks& SrvLiveApply::ProductionHooks() { return g_hooks; }

static void Fresh()
{
	SrvLiveApply::ResetForTest();
	SrvLiveApply::SetHooksForTest(&g_hooks);
	g_log.clear();
	g_network = 0;
	g_networkAsks = 0;
	for(int i = 0; i < SrvLiveApply::kConsumers; ++i)
	{
		g_calls[i] = 0;
		g_lastValue[i] = -1;
		g_result[i] = SrvLiveApply::kApplied;
	}
}

static Vp64Opt::Options Defaults()
{
	Vp64Opt::Options o;
	o.SetDefaults();
	return o;
}

int main()
{
	using namespace SrvLiveApply;
	// ---- Choose and ValueOf (pure) ----
	{
		Vp64Opt::Options o = Defaults();
		int applied[kConsumers];
		for(int i = 0; i < kConsumers; ++i)
			applied[i] = ValueOf((Consumer)i, o);
		CHECK(applied[kHiddenEmbarks] == 0 && applied[kDeferAIDiplomacy] == 0 && applied[kGameEventsOneCrossing] == 0 &&
		      applied[kRoadConnectionAnyOwner] == 0);
		CHECK(Choose(applied, o, 0).empty());
		// an extra's own line without its category switch changes nothing it acts on
		o.value[Vp64Opt::kDeferAIDiplomacy] = 1;
		o.value[Vp64Opt::kRoadConnectionAnyOwner] = 1;
		CHECK(Choose(applied, o, 0).empty());
		// the switches on: both extras in effect (RoadConnectionAnyOwner needs no other extra: X3.16)
		o.value[Vp64Opt::kEnableGameplayChanges] = 1;
		o.value[Vp64Opt::kEnableVisualAdditions] = 1;
		std::vector<Step> s = Choose(applied, o, 0);
		CHECK(s.size() == 2 && s[0].consumer == kDeferAIDiplomacy && s[0].value == 1 && !s[0].hold &&
		      s[1].consumer == kRoadConnectionAnyOwner && s[1].value == 1 && !s[1].hold);
		o.value[Vp64Opt::kHiddenEmbarks] = 1;
		o.value[Vp64Opt::kGameEventsOneCrossing] = 1;
		s = Choose(applied, o, 0);
		CHECK(s.size() == 4 && s[0].consumer == kHiddenEmbarks && s[1].consumer == kDeferAIDiplomacy &&
		      s[2].consumer == kGameEventsOneCrossing && s[3].consumer == kRoadConnectionAnyOwner);
		// a network game (and the type not known): every must-match one held, the picture-only road not
		for(int net = -1; net <= 1; net += 2)
		{
			s = Choose(applied, o, net);
			CHECK(s.size() == 4 && s[0].hold && s[1].hold && s[2].hold && !s[3].hold);
		}
		CHECK(HeldInNetworkGame(kHiddenEmbarks) && HeldInNetworkGame(kDeferAIDiplomacy) &&
		      HeldInNetworkGame(kGameEventsOneCrossing) && !HeldInNetworkGame(kRoadConnectionAnyOwner));
		CHECK(OptionOf(kHiddenEmbarks) == Vp64Opt::kHiddenEmbarks && OptionOf(kConsumers) == Vp64Opt::kCount);
		CHECK(AtNextTurn(kDeferAIDiplomacy) && !AtNextTurn(kHiddenEmbarks) && !AtNextTurn(kGameEventsOneCrossing) &&
		      !AtNextTurn(kRoadConnectionAnyOwner));
	}

	// ---- the dispatcher: only the changed consumers, the line ----
	{
		Fresh();
		const Vp64Opt::Options a = Defaults();
		Vp64Opt::Options b = a;
		b.value[Vp64Opt::kHiddenEmbarks] = 1;
		b.value[Vp64Opt::kMaxFrameRate] = 60;   // not a consumer of this side: nothing called for it
		SrvLiveApplyDll(a, b, 1, 7, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 1 && g_lastValue[kHiddenEmbarks] == 1 && g_calls[kDeferAIDiplomacy] == 0 &&
		      g_calls[kGameEventsOneCrossing] == 0 && g_calls[kRoadConnectionAnyOwner] == 0 && g_lastTurn == 7);
		CHECK(g_networkAsks == 1);   // a must-match change asks the game type once
		CHECK(LogCount("options: live: [Performance] HiddenEmbarks = 1 applied: fake applied; revision 1 from turn 7 "
		               "(ticket 5670)") == 1 && g_log.size() == 1);
		CHECK(!SrvLiveApplyPending() && AppliedValue(kHiddenEmbarks) == 1);
		// the same values again: nothing
		SrvLiveApplyDll(b, b, 2, 8, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 1 && g_log.size() == 1);
		// back: called with 0
		SrvLiveApplyDll(b, a, 3, 8, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 2 && g_lastValue[kHiddenEmbarks] == 0 && AppliedValue(kHiddenEmbarks) == 0);
		// a picture-only change never asks the game type
		g_networkAsks = 0;
		Vp64Opt::Options c = a;
		c.value[Vp64Opt::kEnableVisualAdditions] = 1;
		c.value[Vp64Opt::kRoadConnectionAnyOwner] = 1;
		SrvLiveApplyDll(a, c, 4, 9, NULL);
		CHECK(g_calls[kRoadConnectionAnyOwner] == 1 && g_networkAsks == 0 &&
		      LogCount("options: live: [Extras] RoadConnectionAnyOwner = 1 applied:") == 1);
		// the switch alone off: the extra's state goes to 0, its consumer is called with 0
		Vp64Opt::Options d = c;
		d.value[Vp64Opt::kEnableVisualAdditions] = 0;
		SrvLiveApplyDll(c, d, 5, 9, NULL);
		CHECK(g_calls[kRoadConnectionAnyOwner] == 2 && g_lastValue[kRoadConnectionAnyOwner] == 0);
	}

	// ---- the first call takes `before` as the values the consumers act on (the start) ----
	{
		Fresh();
		Vp64Opt::Options start = Defaults();
		start.value[Vp64Opt::kHiddenEmbarks] = 1;
		SrvLiveApplyDll(start, start, 0, 0, NULL);   // revision 0 equal to the start read: nothing
		CHECK(g_calls[kHiddenEmbarks] == 0 && AppliedValue(kHiddenEmbarks) == 1 && g_log.empty());
		Fresh();
		Vp64Opt::Options proxy0 = Defaults();   // revision 0 differs from the start read: the proxy's is applied
		SrvLiveApplyDll(start, proxy0, 0, 0, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 1 && g_lastValue[kHiddenEmbarks] == 0);
	}

	// ---- the network hold ----
	{
		Fresh();
		const Vp64Opt::Options a = Defaults();
		Vp64Opt::Options b = a;
		b.value[Vp64Opt::kHiddenEmbarks] = 1;
		b.value[Vp64Opt::kEnableVisualAdditions] = 1;
		b.value[Vp64Opt::kRoadConnectionAnyOwner] = 1;
		g_network = 1;
		SrvLiveApplyDll(a, b, 1, 20, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 0 && g_calls[kRoadConnectionAnyOwner] == 1);   // the picture-only one goes on
		CHECK(LogCount("options: LOUD: live: [Performance] HiddenEmbarks = 1 held: a network game runs") == 1 &&
		      LogCount("(Multiplayer: must match); the value in force 0 stays, and 1 takes effect at the first safe point "
		               "outside a network game") == 1);
		CHECK(SrvLiveApplyPending() && AppliedValue(kHiddenEmbarks) == 0);
		// the next safe points of the network game: still held, one line only
		SrvLiveApplyDll(b, b, 1, 21, NULL);
		SrvLiveApplyDll(b, b, 1, 22, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 0 && LogCount("held: a network game runs") == 1 && SrvLiveApplyPending());
		// the network game has ended (a new single-player start): applied, nothing waits
		g_network = 0;
		SrvLiveApplyDll(b, b, 1, 0, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 1 && g_lastValue[kHiddenEmbarks] == 1 && !SrvLiveApplyPending());
		// the game type not known (no context): the safe side, held
		Fresh();
		g_network = -1;
		SrvLiveApplyDll(a, b, 1, 3, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 0 && SrvLiveApplyPending() && LogCount("held:") == 1);
		// withdrawn: the file gives the value in force again before the hold ends
		SrvLiveApplyDll(b, a, 2, 4, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 0 && !SrvLiveApplyPending() &&
		      LogCount("options: live: [Performance] HiddenEmbarks: the waiting change is withdrawn: the value in force 0 "
		               "is wanted again (revision 2, turn 4; ticket 5670)") == 1);
		// held again with another value after a withdrawal: a new line
		SrvLiveApplyDll(a, b, 3, 5, NULL);
		CHECK(LogCount("held:") == 2);
	}

	// ---- a retry (GameEventsOneCrossing between raises) and a refusal ----
	{
		Fresh();
		const Vp64Opt::Options a = Defaults();
		Vp64Opt::Options b = a;
		b.value[Vp64Opt::kGameEventsOneCrossing] = 1;
		g_result[kGameEventsOneCrossing] = kRetry;
		SrvLiveApplyDll(a, b, 1, 2, NULL);
		SrvLiveApplyDll(b, b, 1, 2, NULL);
		CHECK(g_calls[kGameEventsOneCrossing] == 2 && SrvLiveApplyPending() &&
		      LogCount("options: LOUD: live: [Performance] GameEventsOneCrossing = 1 not yet: fake busy; the value in force 0 "
		               "stays, tried again at every safe point") == 1);
		g_result[kGameEventsOneCrossing] = kApplied;
		SrvLiveApplyDll(b, b, 1, 3, NULL);
		CHECK(g_calls[kGameEventsOneCrossing] == 3 && !SrvLiveApplyPending() && AppliedValue(kGameEventsOneCrossing) == 1 &&
		      LogCount("GameEventsOneCrossing = 1 applied: fake applied; revision 1 from turn 3") == 1);
		// a refusal: LOUD once, not tried again, nothing waits
		Fresh();
		g_result[kHiddenEmbarks] = kCannot;
		Vp64Opt::Options h = a;
		h.value[Vp64Opt::kHiddenEmbarks] = 1;
		SrvLiveApplyDll(a, h, 1, 2, NULL);
		SrvLiveApplyDll(h, h, 1, 3, NULL);
		CHECK(g_calls[kHiddenEmbarks] == 1 && !SrvLiveApplyPending() &&
		      LogCount("options: LOUD: live: [Performance] HiddenEmbarks = 1 cannot be applied: fake no export") == 1);
	}

	// ---- DeferAIDiplomacy: the first safe point of the next game turn ----
	{
		Fresh();
		Vp64Opt::Options a = Defaults();
		a.value[Vp64Opt::kEnableGameplayChanges] = 1;
		Vp64Opt::Options b = a;
		b.value[Vp64Opt::kDeferAIDiplomacy] = 1;
		SrvLiveApplyDll(a, b, 1, 5, NULL);
		SrvLiveApplyDll(b, b, 1, 5, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 0 && SrvLiveApplyPending() &&
		      LogCount("options: live: [Extras] DeferAIDiplomacy = 1 waits for the first safe point of the next game turn") == 1);
		SrvLiveApplyDll(b, b, 1, 6, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 1 && g_lastValue[kDeferAIDiplomacy] == 1 && g_lastTurn == 6 &&
		      !SrvLiveApplyPending() && LogCount("[Extras] DeferAIDiplomacy = 1 applied: fake applied; revision 1 from turn 6") == 1);
		// the switch off in turn 9: off from turn 10
		Vp64Opt::Options c = b;
		c.value[Vp64Opt::kEnableGameplayChanges] = 0;
		SrvLiveApplyDll(b, c, 2, 9, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 1);
		SrvLiveApplyDll(c, c, 2, 10, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 2 && g_lastValue[kDeferAIDiplomacy] == 0);
		// the turn not known: at once
		Fresh();
		SrvLiveApplyDll(a, b, 1, -1, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 1);
		// a change seen in turn 5, withdrawn, made again in turn 8: waits for turn 9 (the turn it was seen again)
		Fresh();
		SrvLiveApplyDll(a, b, 1, 5, NULL);
		SrvLiveApplyDll(b, a, 2, 5, NULL);
		CHECK(!SrvLiveApplyPending() && LogCount("DeferAIDiplomacy: the waiting change is withdrawn") == 1);
		SrvLiveApplyDll(a, b, 3, 8, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 0 && SrvLiveApplyPending());
		SrvLiveApplyDll(b, b, 3, 9, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 1);
		// held in a network game first, then the next turn's first safe point outside it
		Fresh();
		g_network = 1;
		SrvLiveApplyDll(a, b, 1, 5, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 0 && LogCount("DeferAIDiplomacy = 1 held:") == 1);
		g_network = 0;
		SrvLiveApplyDll(b, b, 1, 0, NULL);   // a new start, turn 0: seen now, applied from turn 1
		CHECK(g_calls[kDeferAIDiplomacy] == 0);
		SrvLiveApplyDll(b, b, 1, 1, NULL);
		CHECK(g_calls[kDeferAIDiplomacy] == 1);
	}

	// ---- the network hold at the message (HoldNetworkChanges): every option changed at once ----
	{
		const Vp64Opt::Options base = Defaults();
		Vp64Opt::Options dec = base;
		int nMust = 0, nPicture = 0;
		for(int i = 0; i < Vp64Opt::kCount; ++i)
		{
			const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
			if(!d.key || !d.key[0] || d.minValue == d.maxValue)
				continue;
			dec.value[i] = d.defaultValue == d.maxValue ? d.minValue : d.maxValue;   // another valid value
			dec.fromFile[i] = 1;
			if(d.multiplayer == Vp64Opt::kMpPictureOnly)
				++nPicture;
			else
				++nMust;
		}
		strcpy_s(dec.text[Vp64Opt::kWindowTitlePrefix], "x ");
		const bool textPicture = Vp64Opt::TextDefinition(Vp64Opt::kWindowTitlePrefix).multiplayer == Vp64Opt::kMpPictureOnly;
		const Vp64Opt::Options wanted = dec;
		char names[8192];
		const int n = HoldNetworkChanges(base, &dec, names, sizeof(names));
		CHECK(nMust > 0 && nPicture > 0 && n == nMust + (textPicture ? 0 : 1));
		bool ok = true;
		for(int i = 0; i < Vp64Opt::kCount; ++i)
		{
			const bool picture = Vp64Opt::Definition((Vp64Opt::Id)i).multiplayer == Vp64Opt::kMpPictureOnly;
			// held: back to the revision before (value and mark); picture-only: passed as received
			const Vp64Opt::Options& expect = picture ? wanted : base;
			ok = ok && dec.value[i] == expect.value[i] && dec.fromFile[i] == expect.fromFile[i];
		}
		CHECK(ok);
		CHECK(strcmp(dec.text[Vp64Opt::kWindowTitlePrefix], textPicture ? "x " : base.text[Vp64Opt::kWindowTitlePrefix]) == 0);
		CHECK(strstr(names, "[Performance] HiddenEmbarks 0 -> 1") != NULL && strstr(names, "[Extras] DeferAIDiplomacy 0 -> 1") &&
		      strstr(names, "[Performance] GameEventsOneCrossing 0 -> 1") && !strstr(names, "RoadConnectionAnyOwner"));
		// nothing changed: nothing held, an empty list
		Vp64Opt::Options same = base;
		CHECK(HoldNetworkChanges(base, &same, names, sizeof(names)) == 0 && names[0] == 0);
		// a short buffer: cut, still every value held
		dec = wanted;
		char small[16];
		CHECK(HoldNetworkChanges(base, &dec, small, sizeof(small)) == n && strlen(small) < sizeof(small));
		CHECK(dec.value[Vp64Opt::kHiddenEmbarks] == 0);
	}

#if defined(LIVE_APPLY_TEST_INJECT_FAIL)
	CHECK(false);   // the runner's negative test: this binary must fail
#endif
	printf("live-apply host test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
