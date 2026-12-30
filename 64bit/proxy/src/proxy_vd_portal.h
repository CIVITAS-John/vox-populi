// proxy_vd_portal.h - Vox Deorum: opens VD's portal, a page in the player's browser, from the game's menus.
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// The menus' Lua cannot open a browser, and VD's connection to the game exists only inside a game. This runs in the game's
// own process, which owns the foreground, so Windows lets the browser come to the front.
//
// While VD controls the desktop game it answers every connection to a named pipe with the portal's address
// (vox-agents/src/agents/runtime/services.ts, claimDesktop). Only http://127.0.0.1:<port> is accepted from it.
//
// The Lua side is the global table VoxDeorumPortal, used by civ5-mod/UI/Portal/VoxDeorumPortalMenu.lua:
//   IsRunning()  true while VD answers. Cheap enough to ask once a second.
//   Open()       opens the portal on a thread of its own. false when that thread could not start.
#pragma once

struct lua_State;

namespace ProxyVdPortal
{
// Whether text is exactly the address of a local web server, such as http://127.0.0.1:5555.
bool IsPortalUrl(const char* text);

// Sets the global table VoxDeorumPortal in a registration state, which the EXE copies into every UI context.
void AddTable(lua_State* L);

// Ends a click still being handled, waiting for it at most 2 seconds. Called from the proxy's orderly shutdown, so the EXE can
// load a fresh proxy after it. If the browser takes longer, the module stays loaded until that thread is done.
void Finish();
}  // namespace ProxyVdPortal
