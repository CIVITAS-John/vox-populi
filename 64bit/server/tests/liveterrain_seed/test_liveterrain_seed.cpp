// test_liveterrain_seed.cpp - host test of server/src/srv_liveterrain_seed.cpp (ticket 5870; the file: ticket 4912): what it
// registers, the reader without a game DLL in the process, and the report that the running server writes for a seed it could
// not read. No DLL, no game: the registration functions, SrvExeCrash::ReportServerFailure and SrvLog are stubs here.
// Built and run by run_liveterrain_seed_test.py.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_common.h"
#include "remote/srv_exe_crash.h"
#include <stdarg.h>
#include <stdio.h>
#include <string>

typedef bool (*SeedFn)(unsigned int& seed, std::string& why);
typedef void (*FaultFn)(const std::string& why);
static SeedFn g_seed = NULL;     // set before main by the static object of srv_liveterrain_seed.cpp
static FaultFn g_fault = NULL;
namespace srvrender
{
namespace liveterrain
{
void SetMapSeedSource(SeedFn fn) { g_seed = fn; }
void SetMapSeedFaultReport(FaultFn fn) { g_fault = fn; }
}  // namespace liveterrain
}  // namespace srvrender

static int g_reports = 0;
static bool g_reportOn = true;
static std::string g_stage, g_failure, g_summary, g_log;
namespace SrvExeCrash
{
std::string ReportServerFailure(const ServerFailure& f, bool* pOn)
{
	++g_reports;
	g_stage = f.stage;
	g_failure = f.failure;
	g_summary = f.summary;
	*pOn = g_reportOn;
	return g_reportOn ? std::string("X:\\reports\\seed") : std::string();
}
}  // namespace SrvExeCrash
void SrvLog(const char* szFormat, ...)
{
	char b[1024];
	va_list va;
	va_start(va, szFormat);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, szFormat, va);
	va_end(va);
	g_log = b;
}

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                       \
	do                                                                 \
	{                                                                  \
		if(c)                                                          \
			++g_pass;                                                  \
		else                                                           \
		{                                                              \
			++g_fail;                                                  \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);        \
		}                                                              \
	} while(0)

static bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main()
{
	CHECK(g_seed != NULL && g_fault != NULL);
	if(!g_seed || !g_fault)
		return 1;
	unsigned int seed = 7;
	std::string why;
	CHECK(!g_seed(seed, why) && seed == 7 && why == "no module of this process exports DllGetGameContext");
	CHECK(g_reports == 0);   // the reader itself reports nothing: the scene decides (DecideMapSeed)

	const std::string line = "LOUD: live terrain: load seq 1: the map seed could not be read";
	g_fault(line);
	CHECK(g_reports == 1 && g_stage == "live-terrain-seed" && Has(g_summary, "The game goes on"));
	// the report's first [failure] line names the part that stopped (the box's first line); the log line follows as before
	CHECK(g_failure == "stopped part: its drawing of land that turns to water, or back, during play\n" + line + "\n");
	CHECK(g_log == "live terrain: error report: X:\\reports\\seed");
	g_reportOn = false;
	g_fault(line);
	CHECK(g_reports == 2 && g_log == "live terrain: the error report is off (exe_crash_report)");
	printf("live terrain seed host test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
