// srv_dll_keys.h - options the DLL reads from its environment (ticket 5645, epic 5628, D420).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Some parts of the port of the build "VP64 Multithreaded AI" sit in the DLL and read their switch from an environment
// variable, once per process, and have no export the server could call or ask. The server sets the variable from
// VP64Options.ini just before it loads the DLL. A DLL without the feature ignores the variable and plays as before; the
// server cannot know which of the two it loads, so its line says "asked for" and no more.
// Order: a variable that is already in the environment (a test's or a measurement's) is kept, as for the other options that
// also have a variable (VPSHELL_MAX_FPS, VPPROXY_LEADER_SCENES); else the option; else off (the variable stays unset).
// A later part of the port needs one row in kKeys (srv_dll_keys.cpp), in the change that pins its code.
#pragma once
#include <string>
#include "vp64_options.h"

namespace SrvDllKeys
{
// Call once, before the DLL is loaded. Returns one line for server.log ("dll keys: ...").
std::string Apply(const Vp64Opt::Options& o);
}
