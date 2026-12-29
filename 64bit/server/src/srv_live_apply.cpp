// srv_live_apply.cpp - the DLL thread's apply step of a live options change (ticket 5670 part S): see srv_live_apply.h.
// SPDX-License-Identifier: GPL-3.0-or-later
// DLL-free: the network question and the consumers are the hooks (srv_live_apply_dll.cpp in server.exe; fakes in
// server/tests/live_apply). Every function here runs on the DLL's thread, except SrvLiveApplyPending (one load).
#include "srv_live_apply.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>

void SrvLog(const char* szFormat, ...);   // srv_common.h (server.exe); the test defines its own

namespace
{
bool s_init = false;
int s_value[SrvLiveApply::kConsumers];      // the value each consumer acts on now
int s_heldLogged[SrvLiveApply::kConsumers];  // the value whose network hold was logged (-1 none)
int s_retryLogged[SrvLiveApply::kConsumers]; // the value whose retry or wait for the next turn was logged (-1 none)
int s_seenValue[SrvLiveApply::kConsumers];   // AtNextTurn: the value whose change was first seen ...
int s_seenTurn[SrvLiveApply::kConsumers];    // ... in this game turn
volatile LONG s_pending = 0;
const SrvLiveApply::Hooks* s_testHooks = NULL;

const char* SectionOf(SrvLiveApply::Consumer c) { return Vp64Opt::Definition(SrvLiveApply::OptionOf(c)).section; }
const char* KeyOf(SrvLiveApply::Consumer c) { return Vp64Opt::Definition(SrvLiveApply::OptionOf(c)).key; }
}  // namespace

namespace SrvLiveApply
{
Vp64Opt::Id OptionOf(Consumer c)
{
	switch (c)
	{
	case kHiddenEmbarks: return Vp64Opt::kHiddenEmbarks;
	case kDeferAIDiplomacy: return Vp64Opt::kDeferAIDiplomacy;
	case kGameEventsOneCrossing: return Vp64Opt::kGameEventsOneCrossing;
	case kRoadConnectionAnyOwner: return Vp64Opt::kRoadConnectionAnyOwner;
	default: break;
	}
	return Vp64Opt::kCount;
}

int ValueOf(Consumer c, const Vp64Opt::Options& o)
{
	switch (c)
	{
	case kHiddenEmbarks: return o.HiddenEmbarks() ? 1 : 0;
	case kDeferAIDiplomacy: return Vp64Opt::Extra(o, Vp64Opt::kDeferAIDiplomacy).on ? 1 : 0;
	case kGameEventsOneCrossing: return o.GameEventsOneCrossing() == 1 ? 1 : 0;
	case kRoadConnectionAnyOwner: return Vp64Opt::Extra(o, Vp64Opt::kRoadConnectionAnyOwner).on ? 1 : 0;
	default: break;
	}
	return 0;
}

bool HeldInNetworkGame(Consumer c)
{
	const Vp64Opt::Id id = OptionOf(c);
	return id >= Vp64Opt::kCount || Vp64Opt::Definition(id).multiplayer != Vp64Opt::kMpPictureOnly;
}

std::vector<Step> Choose(const int applied[kConsumers], const Vp64Opt::Options& wanted, int network)
{
	std::vector<Step> out;
	for (int i = 0; i < kConsumers; ++i)
	{
		const Consumer c = (Consumer)i;
		const int v = ValueOf(c, wanted);
		if (v == applied[i])
			continue;
		Step s;
		s.consumer = c;
		s.value = v;
		s.hold = network != 0 && HeldInNetworkGame(c);
		out.push_back(s);
	}
	return out;
}

bool AtNextTurn(Consumer c) { return c == kDeferAIDiplomacy; }

int HoldNetworkChanges(const Vp64Opt::Options& base, Vp64Opt::Options* dec, char* names, size_t cap)
{
	int n = 0;
	size_t at = 0;
	if (cap) names[0] = 0;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
		if (d.multiplayer == Vp64Opt::kMpPictureOnly || dec->value[i] == base.value[i])
			continue;
		if (at < cap)
		{
			const int w = _snprintf_s(names + at, cap - at, _TRUNCATE, "%s[%s] %s %d -> %d", n ? ", " : "", d.section, d.key,
			                          base.value[i], dec->value[i]);
			at = w < 0 ? cap : at + (size_t)w;
		}
		dec->value[i] = base.value[i];
		dec->fromFile[i] = base.fromFile[i];
		++n;
	}
	for (int t = 0; t < Vp64Opt::kTextCount; ++t)
	{
		const Vp64Opt::TextDef& d = Vp64Opt::TextDefinition((Vp64Opt::TextId)t);
		if (d.multiplayer == Vp64Opt::kMpPictureOnly || strcmp(dec->text[t], base.text[t]) == 0)
			continue;
		if (at < cap)
		{
			const int w = _snprintf_s(names + at, cap - at, _TRUNCATE, "%s[%s] %s \"%s\" -> \"%s\"", n ? ", " : "", d.section,
			                          d.key, base.text[t], dec->text[t]);
			at = w < 0 ? cap : at + (size_t)w;
		}
		memcpy(dec->text[t], base.text[t], sizeof(dec->text[t]));
		dec->textFromFile[t] = base.textFromFile[t];
		++n;
	}
	return n;
}

void SetHooksForTest(const Hooks* h) { s_testHooks = h; }

void ResetForTest()
{
	s_init = false;
	InterlockedExchange(&s_pending, 0);
}

int AppliedValue(Consumer c) { return s_init && c >= 0 && c < kConsumers ? s_value[c] : -1; }
}  // namespace SrvLiveApply

bool SrvLiveApplyPending() { return s_pending != 0; }

void SrvLiveApplyDll(const Vp64Opt::Options& before, const Vp64Opt::Options& after, int revision, int turn,
                     ICvGameContext1* ctx)
{
	using namespace SrvLiveApply;
	if (!s_init)
	{
		// the consumers took the values of the start (SrvOptions(), which AtDllSafePoint's `before` is the first time)
		for (int i = 0; i < kConsumers; ++i)
		{
			s_value[i] = ValueOf((Consumer)i, before);
			s_heldLogged[i] = -1;
			s_retryLogged[i] = -1;
			s_seenValue[i] = -1;
			s_seenTurn[i] = -1;
		}
		s_init = true;
	}
	const Hooks& h = s_testHooks ? *s_testHooks : ProductionHooks();
	// a held or retried change that the new values withdraw (the value in force again)
	for (int i = 0; i < kConsumers; ++i)
	{
		const Consumer c = (Consumer)i;
		if ((s_heldLogged[i] >= 0 || s_retryLogged[i] >= 0) && ValueOf(c, after) == s_value[i])
		{
			SrvLog("options: live: [%s] %s: the waiting change is withdrawn: the value in force %d is wanted again "
			       "(revision %d, turn %d; ticket 5670)", SectionOf(c), KeyOf(c), s_value[i], revision, turn);
			s_heldLogged[i] = s_retryLogged[i] = s_seenValue[i] = -1;
		}
	}
	std::vector<Step> steps = Choose(s_value, after, 0);
	bool askNetwork = false;
	for (size_t k = 0; k < steps.size(); ++k)
		askNetwork = askNetwork || HeldInNetworkGame(steps[k].consumer);
	if (askNetwork)
	{
		const int net = h.network ? h.network(ctx) : -1;
		steps = Choose(s_value, after, net);
	}
	bool pending = false;
	for (size_t k = 0; k < steps.size(); ++k)
	{
		const Step& s = steps[k];
		const Consumer c = s.consumer;
		if (s.hold)
		{
			pending = true;
			if (s_heldLogged[c] != s.value)
				SrvLog("options: LOUD: live: [%s] %s = %d held: a network game runs (or the DLL's game type is not "
				       "known), and this option must be the same on every machine (Multiplayer: %s); the value in "
				       "force %d stays, and %d takes effect at the first safe point outside a network game, the next "
				       "start (revision %d, turn %d; ticket 5670)", SectionOf(c), KeyOf(c), s.value,
				       Vp64Opt::MultiplayerName(Vp64Opt::Definition(OptionOf(c)).multiplayer), s_value[c], s.value,
				       revision, turn);
			s_heldLogged[c] = s.value;
			continue;
		}
		s_heldLogged[c] = -1;
		if (AtNextTurn(c) && turn >= 0)
		{
			if (s_seenValue[c] != s.value)
			{
				s_seenValue[c] = s.value;
				s_seenTurn[c] = turn;
			}
			if (turn == s_seenTurn[c])
			{
				pending = true;
				if (s_retryLogged[c] != s.value)
					SrvLog("options: live: [%s] %s = %d waits for the first safe point of the next game turn (every AI "
					       "turn of a game turn sees one value, as in a game started or loaded at a turn's start); the "
					       "value in force %d stays in turn %d (revision %d; ticket 5670)", SectionOf(c), KeyOf(c), s.value,
					       s_value[c], turn, revision);
				s_retryLogged[c] = s.value;
				continue;
			}
		}
		std::string what;
		const Result r = h.apply ? h.apply(c, s.value, after, turn, ctx, &what) : kCannot;
		if (r == kApplied)
		{
			SrvLog("options: live: [%s] %s = %d applied: %s; revision %d from turn %d (ticket 5670)", SectionOf(c), KeyOf(c),
			       s.value, what.c_str(), revision, turn);
			s_value[c] = s.value;
			s_retryLogged[c] = s_seenValue[c] = -1;
		}
		else if (r == kRetry)
		{
			pending = true;
			if (s_retryLogged[c] != s.value)
				SrvLog("options: LOUD: live: [%s] %s = %d not yet: %s; the value in force %d stays, tried again at every "
				       "safe point (revision %d, turn %d; ticket 5670)", SectionOf(c), KeyOf(c), s.value, what.c_str(),
				       s_value[c], revision, turn);
			s_retryLogged[c] = s.value;
		}
		else
		{
			SrvLog("options: LOUD: live: [%s] %s = %d cannot be applied: %s (revision %d, turn %d; ticket 5670)",
			       SectionOf(c), KeyOf(c), s.value, what.c_str(), revision, turn);
			s_value[c] = s.value;   // never possible in this process: not tried again
			s_retryLogged[c] = s_seenValue[c] = -1;
		}
	}
	InterlockedExchange(&s_pending, pending ? 1 : 0);
}
