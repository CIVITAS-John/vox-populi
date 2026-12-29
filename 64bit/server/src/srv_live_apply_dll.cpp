// srv_live_apply_dll.cpp - the DLL-facing half of the DLL thread's apply step (ticket 5670 part S): the network question
// and the four consumers of srv_live_apply.h. Runs on the DLL's thread at the safe point before ICvGame1::Update.
// SPDX-License-Identifier: GPL-3.0-or-later
// DLL calls made here: ICvGameContext1::GetPreGame, ICvPreGame1::isNetworkMultiplayerGame and Destroy (a read of
// CvPreGame's game type); the consumers' own calls are named in their files (the two exports, ICvMap1::GetPlot and
// ICvPlot1::IsTradeRoute through SrvRemoteFeed::RetakeConnectionAnyOwner).
#include "srv_live_apply.h"
#include "srv_common.h"
#include "srv_hidden_embark.h"
#include "srv_defer_ai_diplomacy.h"
#include "remote/srv_remote_feed.h"
#include <stdio.h>
#include <string>

namespace
{
int NetworkGame(ICvGameContext1* ctx)
{
	if (!ctx)
		return -1;
	ICvPreGame1* p = ctx->GetPreGame();
	if (!p)
		return -1;
	const bool b = p->isNetworkMultiplayerGame();
	p->Destroy();
	return b ? 1 : 0;
}

SrvLiveApply::Result Apply(SrvLiveApply::Consumer c, int value, const Vp64Opt::Options& o, int turn, ICvGameContext1* ctx,
                           std::string* what)
{
	(void)turn;
	switch (c)
	{
	case SrvLiveApply::kHiddenEmbarks:
		return SrvHiddenEmbark::ApplyLive(value, what) == 0 ? SrvLiveApply::kApplied : SrvLiveApply::kCannot;
	case SrvLiveApply::kDeferAIDiplomacy:
	{
		char line[512];
		Vp64Opt::DescribeExtra(o, Vp64Opt::kDeferAIDiplomacy, line, sizeof(line));
		return SrvDeferAIDiplomacy::ApplyLive(value, line, what) == 0 ? SrvLiveApply::kApplied : SrvLiveApply::kCannot;
	}
	case SrvLiveApply::kGameEventsOneCrossing:
	{
		const int r = SrvRemoteLua::OneCrossingLive(value, what);
		return r == 0 ? SrvLiveApply::kApplied : (r == 2 ? SrvLiveApply::kRetry : SrvLiveApply::kCannot);
	}
	case SrvLiveApply::kRoadConnectionAnyOwner:
	{
		char line[512];
		Vp64Opt::DescribeExtra(o, Vp64Opt::kRoadConnectionAnyOwner, line, sizeof(line));
		SrvSetRoadConnectionAnyOwner(value != 0);
		int changed = 0;
		const int n = SrvRemoteFeed::RetakeConnectionAnyOwner(ctx, value != 0, &changed);
		char sz[900];
		if (n >= 0)
			sprintf_s(sz, "%s; the feed asks the new value from the next plot change, and every plot's connection bit was "
			          "taken again: %d plot(s) with a plain road or railroad looked at, %d record(s) changed (the renderer "
			          "draws those plots again from its next frame)", line, n, changed);
		else
			sprintf_s(sz, "%s; the feed asks the new value from the next plot change; nothing to take again: %s", line,
			          n == -1 ? "the feed is off (no renderer in this server)"
			                  : (n == -2 ? "no plot table yet (the first snapshot gives every plot its bit)"
			                             : "the DLL gave no map"));
		*what = sz;
		if (n == -3)
			return SrvLiveApply::kRetry;   // the bits of the table are not right yet: asked again at the next safe point
		return SrvLiveApply::kApplied;
	}
	default:
		break;
	}
	*what = "not a consumer of the DLL's thread";
	return SrvLiveApply::kCannot;
}

const SrvLiveApply::Hooks s_hooks = {NetworkGame, Apply};
}  // namespace

const SrvLiveApply::Hooks& SrvLiveApply::ProductionHooks() { return s_hooks; }
