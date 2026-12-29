// savemods_unit.cpp - the test program of ticket 0744 (server/tests/remote/test_savemods.py): it links
// server/src/remote/srv_remote_savemods.cpp and srv_exe_crash.cpp with stand-ins for the server functions they use and
// plays the DLL's CustomMods.log lines of a load without the DLL and without the server:
//   savemods_unit.exe case <name> <run dir>    one load as the server's log service hands it over (cases below); the
//                                              end hook is a stand-in for SrvRemote::ReportAndExit (the fatal record,
//                                              then TerminateProcess with the code), unless the case is direct mode
//   savemods_unit.exe fit                      the proxy's ProxyReport::UseFatalRecord (proxy/src/proxy_report.h) over a
//                                              fixed table: "FIT <name> <result> <why>"
// Cases: end, end-nohash (the hook ends the process at the first "Deserialization Error"); direct, direct-nohash (no
// hook: the load reads on; a later render end gets the save-mod-mismatch record); render-nosentinel (the mismatch alone:
// a render end keeps its code); noload (a sentinel line before any load: no end); same (no mismatch, no sentinel: nothing
// changes, D239); second (a hook that returns: called once for two sentinel lines).
// Ticket 5245 (fork #59), savemods_unit.exe case <name> <run dir> <save file>: a load of <save file> (its body read
// through server/src/srv_civ5save.cpp, linked with zlib) ends by a read past the end of its stream (exit 6,
// kRtE_StreamRead); the save is looked for among <C5_DOCUMENTS>\My Games\Sid Meier's Civilization 5\ModdedSaves and Saves:
//   cut         the DLL read the whole body the file holds (the load's bytes stand-in gives all of it)
//   cut-more    the DLL read 1 byte more than the file holds (so it is not the loaded save)
//   cut-other   the end is an exception in ICvPlayer1::Read, not in kRtE_StreamRead
//   cut-nofn    no load-bytes function was set (direct mode)
// Ticket 6030, the same command line: the DLL refuses <save file> (5997's line); the save is looked for on a thread of its
// own, and the end comes whatever that search does:
//   refused          the search finds the save (or, with none in the Documents folder, says so)
//   refused-throw    the search throws a C++ exception (from the SrvNow stand-in, on any thread but the first)
//   refused-hang     the search does not come back (the SrvNow stand-in sleeps there)
//   refused-fault    the search reads memory that is not there
//   refused-late     the search comes back after the wait, and the process still runs: it logs nothing any more
//   refused-locked   the save cannot be opened (this program holds it open without sharing)
// Server functions stood in: SrvLog (stdout and <run dir>\server.log), SrvRunDir, SrvCfgStr, SrvNow, SrvBuildIdText, and
// SrvRt::PulledBytes (the load's bytes: the save's body prefix, LoadBytes below). The save container's Civ5* readers are
// the real ones (srv_civ5save.cpp; the 0744 cases never reach them: no file name, a body prefix under 64 bytes).
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#include "../../../proxy/src/proxy_report.h"   // first: its STL settings (pure inline UseFatalRecord only)
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdexcept>
#include <string>
#include <vector>
#include "remote/srv_exe_crash.h"
#include "remote/srv_remote_savemods.h"
#include "srv_civ5save.h"

namespace
{
std::string g_runDir;
LARGE_INTEGER g_t0, g_freq;
CRITICAL_SECTION g_cs;
int g_hookCalls = 0;
int g_trap = 0;             // ticket 6030: SrvNow on another thread: 1 throws, 2 sleeps, 3 faults, 4 is late
DWORD g_mainThread = 0;
ULONGLONG g_refusedAt = 0;   // when the DLL's refusal line was handed over
}  // namespace

void SrvLog(const char* szFormat, ...)
{
	char sz[8192];
	va_list v;
	va_start(v, szFormat);
	vsnprintf(sz, sizeof(sz), szFormat, v);
	va_end(v);
	EnterCriticalSection(&g_cs);
	printf("[log] %s\n", sz);
	fflush(stdout);
	if(!g_runDir.empty())
	{
		FILE* f = NULL;
		if(!fopen_s(&f, (g_runDir + "\\server.log").c_str(), "ab") && f)
		{
			fprintf(f, "[%9.3f] %s\n", 0.0, sz);
			fclose(f);
		}
	}
	LeaveCriticalSection(&g_cs);
}

const char* SrvRunDir() { return g_runDir.c_str(); }
std::string SrvCfgStr(const char*, const char* szDefault) { return szDefault ? szDefault : ""; }
double SrvNow()
{
	if(g_trap && GetCurrentThreadId() != g_mainThread)
	{
		if(g_trap == 1)
			throw std::runtime_error("unit: the search throws (ticket 6030)");
		if(g_trap == 2)
			Sleep(60000);
		if(g_trap == 3)
			RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, NULL);   // as a bad read raises it; ASan does not stop on it
		if(g_trap == 4)
		{
			g_trap = 0;
			Sleep(3500);
		}
	}
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return (double)(t.QuadPart - g_t0.QuadPart) / (double)g_freq.QuadPart;
}
void SrvBuildIdText(char* out, size_t outSize) { _snprintf_s(out, outSize, _TRUNCATE, "build: savemods_unit (ticket 0744 test)"); }

// Ticket 5245: the save container's readers are the real ones (srv_civ5save.cpp and zlib, civ5save_bundle.py).
namespace
{
std::string g_loadBody;      // the cut cases: the save's inflated body (what the DLL read)
size_t g_loadExtra = 0;      // cut-more: bytes the DLL "read" beyond it

// The stand-in of SrvRt::PulledBytes (srv_rt.h): the load's bytes so far
size_t LoadBytes(std::string* prefix, size_t maxPrefix)
{
	if(prefix)
		prefix->assign(g_loadBody, 0, g_loadBody.size() < maxPrefix ? g_loadBody.size() : maxPrefix);
	return g_loadBody.size() + g_loadExtra;
}
}  // namespace

namespace
{
// SrvRemote::ReportAndExit's steps that matter here: the fatal record for every code but 0 and 3, the result line, the end
void StandinReportAndExit(int code, const char* szWhy)
{
	++g_hookCalls;
	printf("END %d\n", code);
	if(g_refusedAt)
		printf("AFTER %llu ms\n", GetTickCount64() - g_refusedAt);
	fflush(stdout);
	if(code != 0 && code != 3)
		SrvExeCrash::WriteFatalRecord(code, szWhy ? szWhy : "");
	SrvLog("result: FAILED: %s", szWhy ? szWhy : "");
	SrvLog("remote: exit code %d (%s)", code, szWhy ? szWhy : "");
	fflush(stdout);
	TerminateProcess(GetCurrentProcess(), (UINT)code);
	for(;;)
		Sleep(1000);
}

void ReturningHook(int code, const char*)
{
	++g_hookCalls;
	printf("HOOK %d\n", code);
	fflush(stdout);
}

// The DLL's lines as its CUSTOMLOG writes them (CvGame::Read's warning, CheckSentinel's error)
const char* kMismatch = "CvGame.cpp[11010]: CvGame::Read - WARNING - Save data hash mismatch! Load will be attempted but "
                        "corruption or crash is likely. Save Hash = [0x9b1c10f9-0xbd3db0a1-0x2727ecfe-0x06656a49] Game Hash = "
                        "[0x4510836f-0x6b3aac37-0x0fa52c26-0x20ec3e4f]";
const char* kSentinel = "CustomMods.cpp[618]: CheckSentinel - Deserialization Error\n";
// CvGlobals.cpp ReportMajorCivCountMismatch (ticket 5997), the part that is read
const char* kRefused = "This save was made with an older version of the DLL. The game will now close.";
const char* kOther = "CustomMods.cpp[100]: CustomMods::prefetchCache - Cached 412 options";

void Begin()
{
	// the hash bytes of the save (as in its body at 4..19) and a short body prefix (the save is never searched for)
	const unsigned char hash[16] = {0xf9, 0x10, 0x1c, 0x9b, 0xa1, 0xb0, 0x3d, 0xbd,
	                                0xfe, 0xec, 0x27, 0x27, 0x49, 0x6a, 0x65, 0x06};
	SrvSaveMods::BeginLoad(NULL, hash, "Release-5.4.8-unit", std::string("short prefix"));
}

void Log(const char* text) { SrvSaveMods::OnDllLog("CustomMods.log", text); }

void Fatal(int code, const char* why)
{
	const bool wrote = SrvExeCrash::WriteFatalRecord(code, why);
	printf("WROTE %d\n", wrote ? 1 : 0);
	fflush(stdout);
}

std::string g_saveFile;   // ticket 5245: the cut cases' save (argv[4])

int Case(const std::string& name)
{
	printf("PID %lu\n", GetCurrentProcessId());
	fflush(stdout);
	if(name.compare(0, 3, "cut") == 0 || name.compare(0, 7, "refused") == 0)
	{
		// Ticket 5245: the load of g_saveFile as srv_remote_savevariant.cpp begins it in remote mode (no file name, the
		// body's hash and first 4 KiB), then the read past the end of its stream: SrvRt::End's ReportAndExit(6, ...)
		std::string data, w;
		Civ5SaveParts parts;
		if(g_saveFile.empty() || !Civ5ReadFile(g_saveFile.c_str(), data) || !Civ5Split(data, parts, w) ||
		   !Civ5Inflate(data, parts, g_loadBody, w) || g_loadBody.size() < 64)
		{
			printf("the save '%s' could not be read: %s\n", g_saveFile.c_str(), w.c_str());
			return 2;
		}
		printf("BODY %zu\n", g_loadBody.size());
		if(name == "cut-more")
			g_loadExtra = 1;
		if(name != "cut-nofn")
			SrvSaveMods::SetLoadBytesFn(&LoadBytes);
		SrvSaveMods::SetEndHook(&StandinReportAndExit);
		SrvSaveMods::BeginLoad(NULL, reinterpret_cast<const unsigned char*>(g_loadBody.data()) + 4, "Release-5.5-unit",
		                       g_loadBody.substr(0, 4096));
		if(name.compare(0, 7, "refused") == 0)
		{
			g_mainThread = GetCurrentThreadId();
			g_trap = name == "refused-throw" ? 1 : name == "refused-hang" ? 2 : name == "refused-fault" ? 3 :
			         name == "refused-late" ? 4 : 0;
			if(name == "refused-late")
				SrvSaveMods::SetEndHook(&ReturningHook);
			if(name == "refused-locked" &&
			   CreateFileA(g_saveFile.c_str(), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL) == INVALID_HANDLE_VALUE)
				return 2;
			g_refusedAt = GetTickCount64();
			Log(kRefused);
			if(name == "refused-late")
			{
				Sleep(1500);
				printf("TRAP %d\n", g_trap);
				return 0;
			}
		}
		printf("RETURNED\n");
		Fatal(6, name == "cut-other" ? "exe_exception: the engine threw a C++ exception in ICvPlayer1::Read (unit)"
		                             : "exe_exception: the engine threw a C++ exception in kRtE_StreamRead (exe_exception: "
		                               "rtE:StreamRead threw a C++ exception of unknown type)");
		return 0;
	}
	if(name == "end" || name == "end-nohash")
	{
		SrvSaveMods::SetEndHook(&StandinReportAndExit);
		Begin();
		Log(kOther);
		if(name == "end")
			Log(kMismatch);
		Log(kSentinel);
		printf("RETURNED\n");   // must not be reached
		return 0;
	}
	if(name == "direct" || name == "direct-nohash")
	{
		Begin();
		if(name == "direct")
			Log(kMismatch);
		Log(kSentinel);
		Log(kSentinel);
		printf("RETURNED\n");
		Fatal(5, name == "direct" ? "ice: the render pass faulted" : "units: the unit readiness was lost");
		return 0;
	}
	if(name == "render-nosentinel")
	{
		SrvSaveMods::SetEndHook(&StandinReportAndExit);
		Begin();
		Log(kMismatch);
		printf("RETURNED\n");
		Fatal(5, "ice: the render pass faulted");
		return 0;
	}
	if(name == "noload")
	{
		SrvSaveMods::SetEndHook(&StandinReportAndExit);
		Log(kSentinel);
		printf("RETURNED\n");
		return 0;
	}
	if(name == "same")
	{
		SrvSaveMods::SetEndHook(&StandinReportAndExit);
		Begin();
		Log(kOther);
		Log("CvGame.cpp[11020]: CvGame::Read - Potential savefile format mismatch");
		printf("RETURNED\n");
		Fatal(6, "exe_exception: the engine threw a C++ exception in ICvPlayer1::Read");
		return 0;
	}
	if(name == "second")
	{
		SrvSaveMods::SetEndHook(&ReturningHook);
		Begin();
		Log(kMismatch);
		Log(kSentinel);
		Log(kSentinel);
		printf("RETURNED hooks=%d\n", g_hookCalls);
		return 0;
	}
	printf("unknown case %s\n", name.c_str());
	return 2;
}

int Fit()
{
	struct Row
	{
		const char* name;
		bool ended;
		unsigned long exit, pid, recExit;
		bool recHasPid;
		unsigned long recPid;
	};
	static const Row rows[] = {
	    {"match", true, 5, 100, 5, true, 100},
	    {"match-nopid", true, 5, 100, 5, false, 0},
	    {"running", false, 259, 100, 5, false, 0},
	    {"av-pid", true, 0xC0000005ul, 100, 5, true, 100},
	    {"cxx-pid", true, 0xE06D7363ul, 100, 6, true, 100},
	    {"bp-pid", true, 0x80000003ul, 100, 5, true, 100},
	    {"av-nopid", true, 0xC0000005ul, 100, 5, false, 0},
	    {"av-otherpid", true, 0xC0000005ul, 100, 5, true, 104},
	    {"av-pid-unknown", true, 0xC0000005ul, 0, 5, true, 0},
	    {"ctrlc-pid", true, 0xC000013Aul, 100, 5, true, 100},
	    {"exit1-pid", true, 1, 100, 5, true, 100},
	    {"exit6-pid", true, 6, 100, 5, true, 100},
	};
	for(size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
	{
		const Row& r = rows[i];
		std::string why;
		const ProxyReport::FatalUse u = ProxyReport::UseFatalRecord(r.ended, r.exit, r.pid, r.recExit, r.recHasPid, r.recPid, &why);
		printf("FIT %s %d %s\n", r.name, (int)u, why.empty() ? "-" : why.c_str());
	}
	fflush(stdout);
	return 0;
}
}  // namespace

int main(int argc, char** argv)
{
	InitializeCriticalSection(&g_cs);
	QueryPerformanceFrequency(&g_freq);
	QueryPerformanceCounter(&g_t0);
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	if(argc >= 4 && !strcmp(argv[1], "case"))
	{
		g_runDir = argv[3];
		if(argc >= 5)
			g_saveFile = argv[4];
		return Case(argv[2]);
	}
	if(argc >= 2 && !strcmp(argv[1], "fit"))
		return Fit();
	printf("usage: savemods_unit case <name> <run dir> [<save file>] | fit\n");
	return 2;
}
