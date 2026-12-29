// stub_srv_common.h - the runner copies this beside a copy of srv_options.cpp as srv_common.h: the few names of the server's
// own header that file uses, without the DLL's headers (ticket 5732).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <stdio.h>
#include <string>

void SrvLog(const char* szFormat, ...);
std::string SrvCfgStr(const char* key);

// the two calls NoteNetworkGame makes
class ICvPreGame1
{
public:
	virtual bool isNetworkMultiplayerGame() = 0;
	virtual void Destroy() = 0;
};
class ICvGameContext1
{
public:
	virtual ICvPreGame1* GetPreGame() = 0;
};
