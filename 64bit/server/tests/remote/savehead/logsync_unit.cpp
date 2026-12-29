// logsync_unit.cpp - ticket 5997: the wait after a refusal (srvrender::LogSync, the real log writer of
// server/src/render/srv_render_common.cpp) is bounded, and is none on the writer's own thread. Prints "<case> <result> <ms>".
//   logsync_unit.exe <dir>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_render_common.h"
#include <stdio.h>
#include <string>

using namespace srvrender;

static DWORD s_main;
static volatile LONG s_onWriter = -1, s_ms = -1;

// The clock of the writer's own lines: called on its thread, with the log's lock held
static double Now()
{
	if(GetCurrentThreadId() != s_main && s_onWriter < 0)
	{
		const ULONGLONG t = GetTickCount64();
		const bool ok = LogSync(2000);
		s_ms = (LONG)(GetTickCount64() - t);
		InterlockedExchange(&s_onWriter, ok ? 1 : 0);
	}
	return 0.0;
}

static void Say(const char* what, bool ok, ULONGLONG ms) { printf("%s %d %llu\n", what, ok ? 1 : 0, ms); }

int main(int argc, char** argv)
{
	s_main = GetCurrentThreadId();
	const std::string path = std::string(argc > 1 ? argv[1] : ".") + "\\server.log";
	FILE* f = NULL;
	if(fopen_s(&f, path.c_str(), "w") || !f)
		return 9;
	ULONGLONG t = GetTickCount64();
	bool ok = LogSync(2000);
	Say("no-writer", ok, GetTickCount64() - t);
	LogSetServerSink(f, &Now);
	if(!LogWriterStart())
		return 8;
	LogQueueServer("refused\n", 8, false);
	t = GetTickCount64();
	ok = LogSync(2000);
	Say("written", ok, GetTickCount64() - t);
	const HANDLE hold = CreateEventW(NULL, TRUE, FALSE, NULL);
	if(!LogTestHoldWriter(hold))
		return 7;
	for(size_t i = 0; i < kLogQueueLines + 10; ++i)   // ten too many: the writer then writes a line of its own
		LogQueueServer("x\n", 2, false);
	t = GetTickCount64();
	ok = LogSync(2000);
	Say("held", ok, GetTickCount64() - t);
	SetEvent(hold);
	LogTestHoldWriter(NULL);
	for(int i = 0; i < 1000 && s_onWriter < 0; ++i)
		Sleep(10);
	Say("own-thread", s_onWriter == 1, (ULONGLONG)s_ms);
	printf("DONE\n");
	return 0;
}
