// The part of the generated header that proxy_wall_release_hook.cpp needs, for wall_release_test.cpp (ticket 5872). The
// real one is written by proxy/gen/gen_runtime.py; test_wall_release.py --src compares the two declarations.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class Proxy_ICvPreGame2
{
};
void ProxyHook_ICvPreGame2_setGameStarted(Proxy_ICvPreGame2& self, bool vp_p0, const void* vp_returnsTo);
void ProxyFwd_ICvPreGame2_setGameStarted(Proxy_ICvPreGame2& self, bool vp_p0);
