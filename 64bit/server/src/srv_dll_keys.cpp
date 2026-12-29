// srv_dll_keys.cpp - options the DLL reads from its environment (ticket 5645): see srv_dll_keys.h.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_dll_keys.h"
#include <windows.h>

namespace SrvDllKeys
{
namespace
{
struct Key
{
	Vp64Opt::Id id;
	const char* variable;  // 1 = on; unset = off
};
const Key kKeys[] = {{Vp64Opt::kSaveWriteBlocks, "VP64_SAVE_WRITE_BLOCKS"}};  // tickets 5640, 5758
}  // namespace

std::string Apply(const Vp64Opt::Options& o)
{
	std::string line = "dll keys (ticket 5645):";
	for (const Key& k : kKeys)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition(k.id);
		const int v = o.value[k.id];
		line += std::string(&k == kKeys ? " [" : "; [") + d.section + "] " + d.key + " = " + std::to_string(v) + ": ";
		char have[2];
		if (GetEnvironmentVariableA(k.variable, have, sizeof(have)) != 0)  // an empty one counts as unset
			line += std::string(k.variable) + " is already set in the environment: kept, the option is not passed";
		else if (v == 0)
			line += "not asked for";
		else if (SetEnvironmentVariableA(k.variable, "1"))
			line += std::string("asked for (") + k.variable + "=1)";
		else
			line += std::string("LOUD: ") + k.variable + " could not be set (error " + std::to_string(GetLastError()) +
			        "): not asked for";
	}
	return line;
}
}  // namespace SrvDllKeys
