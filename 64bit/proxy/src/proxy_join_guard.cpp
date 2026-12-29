// proxy_join_guard.cpp - ticket 5836: see proxy_join_guard.h.
// VP_JOIN_GUARD_OFFLINE: the core only, for proxy/tests/join_guard/join_guard_unit.cpp.
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>  // before the DLL's headers, which take it in without the window functions (NOUSER)

#ifndef VP_JOIN_GUARD_OFFLINE
#include "proxy_rt_internal.h"
#include "vp_ids.gen.h"
#include "proxy_ifaces.gen.h"
#endif
#include "proxy_join_guard.h"

namespace ProxyJoinGuard
{
void Core::OnRead(Env& env, bool answer)
{
	m_refused = false;
	if (answer || !env.ServerAnswers()) return;  // a server that is gone answers nothing: its own failure route
	m_refused = true;
	if (env.GameStarted())
	{
		env.Log("multiplayer: LOUD: the host of this game does not run this DLL (its settings end with a length that "
		        "cannot be) and the game is starting: the report, the popup, then the end of the game (ticket 5836)");
		env.Stop();
		return;
	}
	if (env.PopupOpen() || (m_shown && env.Ticks() - m_shownAt < kAgainMs))
	{
		env.Log("multiplayer: LOUD: the host of this game does not run this DLL; the popup of an earlier hit is still "
		        "open: no second one (ticket 5836)");
		return;
	}
	m_shown = true;
	m_shownAt = env.Ticks();
	env.Log("multiplayer: LOUD: the host of this game does not run this DLL (its settings end with a length that cannot "
	        "be): the report and the popup; the player is asked to leave the room (ticket 5836)");
	env.Popup();
}

void Core::OnCommit(Env& env)
{
	if (!m_refused) return;
	m_refused = false;
	if (!env.ServerAnswers() || !env.GameStarted()) return;
	env.Log("multiplayer: LOUD: the host of this game does not run this DLL and its settings say that the game has "
	        "started: the report, the popup, then the end of the game (ticket 5836)");
	env.Stop();
}
}  // namespace ProxyJoinGuard

#ifndef VP_JOIN_GUARD_OFFLINE
extern "C" ICvGameContext1* DllGetGameContext();  // proxy_rt.cpp: after the boot, the context wrapper

namespace
{
class ProductEnv : public ProxyJoinGuard::Env
{
public:
	bool ServerAnswers() { return ProxyRtInt::ServerAnswers(); }
	bool GameStarted()
	{
		ICvGameContext1* ctx = DllGetGameContext();
		ICvPreGame1* pg = ctx ? ctx->GetPreGame() : NULL;
		if (!pg) return false;
		const bool b = pg->gameStarted();
		pg->Destroy();
		return b;
	}
	// This stage's popup, not another one of the patch: the helper's window class (vp64helper.cpp ShowWindowed, topmost),
	// whose text begins with the head both of its sentences share (kJoinHostRoomHead, kJoinHostStartHead)
	bool PopupOpen()
	{
		static const wchar_t kHead[] = L"The host of this multiplayer game does not run the same patch and modpack";
		const size_t n = sizeof(kHead) / sizeof(kHead[0]) - 1;
		for (HWND w = NULL; (w = FindWindowExW(NULL, w, L"VP64HelperPopup", NULL)) != NULL;)
		{
			HWND edit = FindWindowExW(w, NULL, L"EDIT", NULL);
			wchar_t t[128] = {0};
			DWORD_PTR got = 0;
			if (edit && SendMessageTimeoutW(edit, WM_GETTEXT, n + 1, (LPARAM)t, SMTO_ABORTIFHUNG, 200, &got) &&
			    wcsncmp(t, kHead, n) == 0)
				return true;
		}
		return false;
	}
	unsigned long Ticks() { return GetTickCount(); }
	void Log(const char* line) { ProxyRtInt::LogErrPublic("%s", line); }
	void Popup() { ProxyRtInt::JoinHostRefused(false); }
	void Stop() { ProxyRtInt::JoinHostRefused(true); }
};

ProxyJoinGuard::Core g_core;  // the EXE handles net messages on its main thread only
}  // namespace

bool ProxyHook_ICvNetInitInfo1_Read(Proxy_ICvNetInitInfo1& self, FDataStream& kStream)
{
	const bool b = ProxyFwd_ICvNetInitInfo1_Read(self, kStream);
	ProductEnv env;
	g_core.OnRead(env, b);
	return b;
}

bool ProxyHook_ICvNetInitInfo1_Commit(Proxy_ICvNetInitInfo1& self)
{
	const bool b = ProxyFwd_ICvNetInitInfo1_Commit(self);
	ProductEnv env;
	g_core.OnCommit(env);
	return b;
}
#endif
