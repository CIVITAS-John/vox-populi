// proxy_desync_line.cpp - Vox Populi's out-of-sync chat line names VP64's issue page (ticket 6047, D337).
// Written 2026-12-23 for this repository. Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// When the players' games differ, the DLL sends one sentence to everyone (TXT_KEY_VP_MP_WARNING_DESYNC, CvGame.cpp, the
// turn's end), which asks for a report on Vox Populi's page. In a modpack game the text comes from a file the player's own
// Modpack Maker wrote, so no installed file can change it (research/03-dll-engine-boundary/upstream-lua-fixes.md 20.1).
//
// The hook compares the WHOLE text of the DLL's sendChat with the sentence as Vox Populi's releases have it (kVpLines),
// spaces and line ends around it left out (the Modpack Maker writes them into its file). Equal: VP64's words go out with
// the same target and player. Anything else, another language or a changed sentence included, goes on as it came: the
// generated call gets the same argument bytes; no copy, no lock, no log line. What a player types is the EXE's own chat
// and never comes here. The EXE cuts a chat message at 255 characters, markup included, so kWords stays below that.
//
// VP_DESYNC_LINE_OFFLINE: the core only, for proxy/tests/desync_line/desync_line_unit.cpp, which includes this file.
#ifndef VP_DESYNC_LINE_OFFLINE
#include "proxy_rt_internal.h"  // first: the fork's headers set up <windows.h> their way
#include "proxy_ifaces.gen.h"   // EngHook_/EngFwd_ICvEngineUtility4_sendChat (generated declarations)
#include <windows.h>
#endif
#include "vpipc/marshal.h"
#include <stdint.h>
#include <string.h>

namespace ProxyDesyncLine
{
// tools/mp/oracles/gamesigns.py VP64_CHAT has the same words (its test compares the two)
const char kWords[] =
	"My game is out of sync. If this line comes back, the host can press Force Resync. Please report it with a bug report "
	"zip: [COLOR_CYAN]https://github.com/VoxPopuliTeam/VP64/issues[ENDCOLOR]";

#define VP_DESYNC_HEAD "My client has desynced, undefined behavior may occur. Please open a bug report on GitHub: "
const char* const kVpLines[] = {
	VP_DESYNC_HEAD "[COLOR_CYAN]https://github.com/VoxPopuliTeam/Vox-Populi/issues[ENDCOLOR]",       // Release-5.5.1
	VP_DESYNC_HEAD "[COLOR_CYAN]https://github.com/LoneGazebo/Community-Patch-DLL/issues[ENDCOLOR]",  // Release-5.5
	VP_DESYNC_HEAD "https://github.com/LoneGazebo/Community-Patch-DLL/issues",                       // Release-5.4.8
};
#undef VP_DESYNC_HEAD

inline bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool IsVpLine(const char* s, uint32_t len)
{
	if (!s) return false;
	while (len && IsSpace(*s)) { ++s; --len; }
	while (len && IsSpace(s[len - 1])) --len;
	for (size_t i = 0; i < sizeof(kVpLines) / sizeof(kVpLines[0]); ++i)
		if (len == strlen(kVpLines[i]) && memcmp(s, kVpLines[i], len) == 0) return true;
	return false;
}

// args: sendChat's (text, target, player), not consumed. True: `out` holds the same arguments with VP64's words.
bool Rewrite(const vpipc::Reader& args, vpipc::Writer& out)
{
	vpipc::Reader r = args;
	uint32_t len = 0;
	const char* s = r.cstr(&len);
	if (!IsVpLine(s, len)) return false;
	const int32_t target = r.i32();
	const int32_t player = r.i32();
	if (!r.ok()) return false;  // the generated call answers malformed arguments
	out.str(kWords);
	out.i32(target);
	out.i32(player);
	return !out.overflowed();
}
}  // namespace ProxyDesyncLine

#ifndef VP_DESYNC_LINE_OFFLINE
bool EngHook_ICvEngineUtility4_sendChat(ICvEngineUtility4* self, vpipc::Reader& args, vpipc::Writer& ret, vpipc::Channel& ch)
{
	uint8_t buf[512];
	vpipc::Writer w;
	w.reset(buf, sizeof(buf), false);
	if (!ProxyDesyncLine::Rewrite(args, w)) return EngFwd_ICvEngineUtility4_sendChat(self, args, ret, ch);
	static volatile LONG s_logged = 0;
	if (InterlockedExchange(&s_logged, 1) == 0)
		ProxyRtInt::Log("multiplayer: Vox Populi's out-of-sync chat line was sent with VP64's issue page in it (ticket 6047; "
		                "logged once)");
	vpipc::Reader r(w.data(), w.size());
	return EngFwd_ICvEngineUtility4_sendChat(self, r, ret, ch);
}
#endif
