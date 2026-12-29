// proxy_wall_release_hook.cpp - the hook of ICvPreGame1::setGameStarted (ticket 5872): where the EXE tells the DLL that a
// game has ended, before it takes the cities down. SPDX-License-Identifier: GPL-3.0-or-later
//
// With [Extras] FixWallBuffers off nothing of proxy_wall_release.* is called; the call goes to the server as it always did.
// `vp_returnsTo`: proxy/gen/gen_runtime.py RETURN_ADDRESS_HOOKS. Written 2026-12-20 for this repository.
#include "proxy_ifaces.gen.h"
#include "proxy_options.h"      // LiveOptionsValues
#include "proxy_pool_guard.h"
#include "proxy_wall_release.h"
#include "vp64_options.h"

void ProxyHook_ICvPreGame2_setGameStarted(Proxy_ICvPreGame2& self, bool started, const void* vp_returnsTo)
{
	if (!started)
	{
		Vp64Opt::Options now;
		unsigned revision = 0;
		ProxyRtInt::LiveOptionsValues(&now, &revision);   // each end of a game: the line counts from the next load
		if (Vp64Opt::Extra(now, Vp64Opt::kFixWallBuffers).on) ProxyWallRelease::AtGameEnd(vp_returnsTo, ProxyPoolGuard::MainThread());
		ProxyPoolGuard::GameEnded();
	}
	ProxyFwd_ICvPreGame2_setGameStarted(self, started);
}
