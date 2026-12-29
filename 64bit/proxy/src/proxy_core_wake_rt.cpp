// proxy_core_wake_rt.cpp - the proxy's side of proxy_core_wake.h (ticket 5811): the EXE's method, its build, the log.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "proxy_rt_internal.h"  // first: the fork's headers set up <windows.h> their way
#include "proxy_ifaces.gen.h"
#include "proxy_core_wake.h"
#include "proxy_crash_filter.h"
#include "proxy_exe.h"

namespace
{
bool Pending()
{
	ICvEngineUtility1* eu = ProxyRtInt::EngineUtility();  // the EXE's own object; NULL before and after a game
	return eu && eu->IsGameCoreExecuting();
}

DWORD Now()
{
	return GetTickCount();
}

void LogLine(const char* line, bool loud)
{
	if (loud)
		ProxyRtInt::LogErrPublic("%s", line);
	else
		ProxyRtInt::Log("%s", line);
}

const char* Refuse()
{
	static char s_why[200];
	uint32_t stamp = 0, size = 0;
	if (ProxyExe::BuildOfImage(reinterpret_cast<uintptr_t>(GetModuleHandleA(NULL)), &stamp, &size) != kVpExeBuildUnknown)
		return NULL;
	return ProxyExe::UnknownBuild(s_why, sizeof(s_why), "", stamp, size);
}

struct Install
{
	Install()
	{
		const ProxyCoreWake::Env e = {Pending, Now, LogLine, Refuse, ResumeThread, ProxyCrashFilter::Recorded};
		ProxyCoreWake::SetEnv(e);
	}
} g_install;  // plain assignments, no call: safe under the loader lock
}  // namespace
