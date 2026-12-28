// VP64HeadlessHost.h: tells whether the x64 DLL runs in the server's headless mode, where no UI thread waits for the
// game-core lock: VP64Server.exe (server.exe in older builds) started without --remote. Any other host, or a command
// line that cannot be read, counts as not headless.
#pragma once
#ifndef VP64_HEADLESS_HOST_H
#define VP64_HEADLESS_HOST_H

#include <cstring>

// Checks the program name and command line of this process.
inline bool VP64ComputeHeadlessHost()
{
	char szPath[MAX_PATH];
	const DWORD n = GetModuleFileNameA(NULL, szPath, MAX_PATH);
	if (n == 0 || n >= MAX_PATH)
		return false;
	const char* szName = strrchr(szPath, '\\');
	szName = szName ? szName + 1 : szPath;
	if (_stricmp(szName, "VP64Server.exe") != 0 && _stricmp(szName, "server.exe") != 0)
		return false;
	const char* szCmd = GetCommandLineA();
	if (szCmd == NULL)
		return false;
	return strstr(szCmd, "--remote") == NULL;
}

// Read once, constant afterwards.
inline bool VP64HeadlessHost()
{
	static const bool s_bHeadless = VP64ComputeHeadlessHost();
	return s_bHeadless;
}

#endif // VP64_HEADLESS_HOST_H
