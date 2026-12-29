// logfile_unit.cpp - ticket 5997: the server's own class SrvLogFile (cut from srv_ifaces.cpp by test_savehead.py into
// logfile.gen.h): CustomMods.log's lines reach the save checks also when the file cannot be opened.
//   logfile_unit.exe <run dir>   (writes <run dir>\Logs\...; without that folder every open fails)
// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <errno.h>
#include <share.h>	// Vox Deorum: the class opens the tactical scorer log with _fsopen
#include <tchar.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>

#define HIT(a, b) ((void)0)
static std::string g_run;
const char* SrvRunDir() { return g_run.c_str(); }
struct HostLogFileGen
{
	virtual ~HostLogFileGen() {}
	virtual void Msg(const TCHAR* format, ...) = 0;
	virtual void DebugMsg(const TCHAR* format, ...) = 0;
	virtual void WarningMsg(const TCHAR* format, ...) = 0;
	virtual void ErrorMsg(const TCHAR* format, ...) = 0;
	virtual LPCWSTR GetFileName() const = 0;
};
namespace SrvSaveMods
{
void OnDllLog(const char* log, const char* text) { printf("HEARD %s: %s\n", log, text); }
}
namespace SrvSaveMods
{
bool ParseRefusal(const std::string& s) { return s.find("refused") != std::string::npos; }
}
namespace srvrender
{
bool LogSync(DWORD ms) { printf("SYNC %lu\n", ms); return true; }
}
#include "logfile.gen.h"

int main(int argc, char** argv)
{
	g_run = argc > 1 ? argv[1] : "";
	SrvLogFile mods("custommods.log", true), other("xml.log", true), off("custommods.log", false);
	mods.Msg("refused %d", 1);
	mods.ErrorMsg("error %s", "two");
	other.Msg("not watched");
	off.Msg("not written");
	mods.CloseFile();
	other.CloseFile();
	mods.Msg("after the end");
	printf("DONE\n");
	return 0;
}
