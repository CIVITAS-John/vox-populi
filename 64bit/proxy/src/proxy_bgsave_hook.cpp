// proxy_bgsave_hook.cpp - the engine call that carries the background autosave (ticket 5641, R1): the server's crossing
// of the DLL's ICvEngineUtility::AutoSave(bool initial, bool postTurn). Hand-written; found by the generator by name
// (proxy/gen/gen_runtime.py scan_hooks), as ticket 5642's hooks in proxy_pacing.cpp. SPDX-License-Identifier:
// GPL-3.0-or-later
//
// The build's author (OberjarlMagnus, "VP64 Multithreaded AI" v0.1.0-beta) put a scope into the generated AutoSave
// body by a generator edit (gen_runtime.py); VP64 uses this hook instead (no generator change). With the key off the hook
// only forwards (one cached read of the key). With it on, for AutoSave(false, true) only: the EXE build must be one the
// patch knows (either: import slots, never code bytes, D228), the game must not be multiplayer (the DLL's pregame,
// asked here; network or hot seat runs stock), and ProxyBgSave::Configure must be true (once per session); then the
// generated body runs inside ProxyBgSave::Scope. Everything else is proxy_bgsave.cpp's.
//
// Ticket 5793: with VP64_END_TURN_QUICK_TICK set the crossing of AutoSave(false, true) is also marked in the trace of the
// quick tick after End Turn (proxy_pacing.h), in both cases of the background save; only two times are noted.
#include "proxy_rt_internal.h"  // first: the fork's headers set up <windows.h> their way
#include "proxy_ifaces.gen.h"   // ICvEngineUtility4, EngFwd_ICvEngineUtility4_AutoSave, ICvGameContext1, ICvPreGame1
#include "proxy_bgsave.h"
#include "proxy_pacing.h"       // ticket 5793: the trace's marks
#include "vp64_options.h"   // ticket 5645
#include "proxy_exe.h"          // the build table: the running EXE's build
#include "proxy_session.h"      // ConfigIniPath: the player's My Games folder
#include "proxy_u8.h"
#include <stdio.h>
#include <string>
#include <vector>

extern "C" ICvGameContext1* DllGetGameContext();  // proxy_rt.cpp: after the boot, the context wrapper

namespace
{
// Anything but a single-player game (network, hot seat, play by e-mail), as the DLL's CvPreGame says; an unanswered
// read counts as multiplayer (stock).
bool Multiplayer()
{
	try
	{
		ICvGameContext1* ctx = DllGetGameContext();
		ICvPreGame1* pg = ctx ? ctx->GetPreGame() : NULL;
		if (!pg) return true;
		// only a single-player game (hot seat, network and play by e-mail all run stock)
		const bool mp = pg->gameType() != GAME_SINGLE_PLAYER || pg->isNetworkMultiplayerGame() || pg->isHotSeatGame();
		pg->Destroy();
		return mp;
	}
	catch (...)
	{
		return true;
	}
}

// Once per session: the host the module needs. The worker is the server's own program (its verb
// --stored-save-repack); the folders are Saves and ModdedSaves under the player's My Games folder (the folder of
// config.ini), each with single\auto\ (a modpack installed as DLC saves into Saves, mods into ModdedSaves).
bool ConfigureOnce()
{
	if (ProxyBgSave::Enabled()) return true;
	static volatile LONG s_said = 0;   // the unknown build is said once per process
	ProxyBgSave::Host host;
	char line[600];
	uint32_t stamp = 0, soi = 0;
	const HMODULE exe = GetModuleHandleW(NULL);
	const int build = ProxyExe::BuildOfImage(reinterpret_cast<uintptr_t>(exe), &stamp, &soi);
	if (!VpExeBuildProductReady(build))
	{
		if (InterlockedExchange(&s_said, 1) == 0)
			ProxyRtInt::Log("background autosave (VP64_BACKGROUND_AUTOSAVE, ticket 5641 R1): off: the EXE build is not one "
			                "the patch knows (stamp 0x%08lX, image size 0x%08lX)", (unsigned long)stamp, (unsigned long)soi);
		return false;
	}
	std::wstring ini;
	if (ProxySession::ConfigIniPath(&ini))
	{
		const size_t sep = ini.find_last_of(L'\\');
		if (sep != std::wstring::npos)
		{
			const std::wstring root = ini.substr(0, sep + 1);
			host.folders.push_back(root + L"Saves\\single\\auto\\");
			host.folders.push_back(root + L"ModdedSaves\\single\\auto\\");
		}
	}
	host.worker = U8::Wide(ProxyRtInt::ServerExePath());
	host.image = exe;
	const bool on = ProxyBgSave::Configure(host, line, sizeof(line));
	static std::string s_last;   // game-core thread only: the same refusal is said once
	if (s_last != line)
	{
		s_last = line;
		ProxyRtInt::Log("%s", line);
	}
	return on;
}
// Ticket 5793: the post-turn save's begin and end in the End Turn trace (nothing with that key off).
struct PostTurnMark
{
	bool on;
	explicit PostTurnMark(vpipc::Reader& args) : on(false)
	{
		if (ProxyPacing::EndTurnMode() == ProxyPacing::kEndTurnOff) return;
		vpipc::Reader peek = args;
		const bool initial = peek.b();
		const bool postTurn = peek.b();
		on = peek.ok() && !initial && postTurn;
		if (on) ProxyPacing::EndTurnSaveMark(false);
	}
	~PostTurnMark()
	{
		if (on) ProxyPacing::EndTurnSaveMark(true);
	}
};
}  // namespace

bool EngHook_ICvEngineUtility4_AutoSave(ICvEngineUtility4* self, vpipc::Reader& args, vpipc::Writer& ret, vpipc::Channel& ch)
{
	const PostTurnMark mark(args);
	ProxyBgSave::SetOption(ProxyRtInt::ProxyOptions().BackgroundAutosave() != 0);  // ticket 5645
	if (ProxyBgSave::Key() == 0) return EngFwd_ICvEngineUtility4_AutoSave(self, args, ret, ch);
	vpipc::Reader peek = args;
	const bool initial = peek.b();
	const bool postTurn = peek.b();
	bool active = peek.ok() && !initial && postTurn;
	if (active && Multiplayer()) active = false;
	if (active && !ConfigureOnce()) active = false;
	ProxyBgSave::Scope scope(active);
	return EngFwd_ICvEngineUtility4_AutoSave(self, args, ret, ch);
}
