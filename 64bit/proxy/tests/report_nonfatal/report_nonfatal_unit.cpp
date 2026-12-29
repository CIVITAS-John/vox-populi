// report_nonfatal_unit.cpp - offline unit test of ProxyReport::ReportNonFatal (ticket 5414, 0487's leftover): the one
// shared tail of the proxy's non-fatal reports (D118, D119). Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
//   report_nonfatal_unit.exe <empty work dir>
//
// Built with proxy_report.cpp, proxy_session.cpp and proxy_pack.cpp in the proxy's toolchain (clang-cl -m32, VC9 headers)
// and under MSVC x86 /fsanitize=address (test_report_nonfatal.py). Nothing is started: the helper is a stub, and the
// product default (ProxySession::StartHelper) is called only on a folder with no vp64helper.exe.
//
// The cases:
//   written       the report is written under Root(), every Write line and the last line carry "<prefix>: ", the stub is
//                 started once with "popup" on the folder written, the proxy folder and the options file; no flush
//   failed        the popup did not start: "<prefix>: <popupFailed><helper line>; the game goes on (non-fatal)", one flush
//   noroot        Root() fails: the one FAILED line, the helper on "" (the inline forms' order)
//   scrub         the helper's line goes through Scrub (the profile folder becomes %USERPROFILE%)
//   default       startHelper NULL: ProxySession::StartHelper, which refuses a folder without vp64helper.exe
//   forced        an Input with nonFatal false and d33 true still writes the non-fatal report
//   part          (ticket 5869) stoppedPart is written as the one line "stopped part: <words>" under [failure], also when
//                 the caller did not set nonFatal (the pacing options); no line without it, and none for a session that the
//                 report ends (d33, bootEnded): then the whole 64-bit side stopped
//   carry         (ticket 5928) a report without a box of its own (route S after the server's end): its report.txt is
//                 copied byte for byte into each later report folder with a box (earlier-report-<folder>.txt, listed under
//                 [attachments]) and into the newest folder with a box written before it (later-report-<folder>.txt);
//                 never between two reports with a box, never into another report without a box
//   stuck         (ticket 5945) a report whose writing does not end: a second one is written in its own folder after a bound
//                 and says so, and the first is not touched. The holder waits on a pipe (alive, then ended), faults (the
//                 second report comes from the same thread, as from a crash filter) or meets std::bad_alloc, caught in Write since 6048 (not under
//                 ASan, whose allocator ends the process). Every step has a time limit: a wait without end is a FAIL, not a hang
//   legacy-*      the log lines and flushes are the same as the inline tail every caller had before 5414 (a verbatim
//                 copy below, LegacyTail) for each caller's prefix and popup text, started and not, and with no Root
//   legacy-route-s-*  (ticket 5510) the same for route S's own tail (LegacyRouteS, verbatim) with and without a box: with no
//                 box one more line, one flush after it, no popup; and the order of the lines, the popup's start and the flush
// Prints "ok   <name>" / "FAIL <name> [detail]" and "report_nonfatal_unit: P/N checks passed"; exit 0 when all pass.
#include "proxy_report.h"
#include "proxy_session.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <new>
#include <string>
#include <vector>

namespace
{
int g_pass = 0, g_fail = 0;

void Check(const std::string& name, bool ok, const std::string& detail = std::string())
{
	if (ok)
		++g_pass;
	else
		++g_fail;
	printf("%s %s%s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), (!ok && !detail.empty()) ? "  [" : "",
	       ok ? "" : detail.c_str(), (!ok && !detail.empty()) ? "]" : "");
	fflush(stdout);
}

std::vector<std::string> g_log;
int g_flushes = 0;
std::string g_order;   // ticket 5510: one letter per event since Reset: L a line, S the popup's start, F a flush
void LogTo(const char* line)
{
	g_log.push_back(line ? line : "(null)");
	g_order += 'L';
}
void Flush()
{
	++g_flushes;
	g_order += 'F';
}

// The stub helper start: what it was handed, and what it answers.
struct Stub
{
	int calls;
	std::wstring proxyDir, verb, reportDir, ini;
	bool result;
	std::string line;
} g_stub;

bool StubStart(const std::wstring& proxyDir, const std::wstring& verb, const std::wstring& reportDir,
               const std::wstring& optionsIni, std::string* line)
{
	++g_stub.calls;
	g_order += 'S';
	g_stub.proxyDir = proxyDir;
	g_stub.verb = verb;
	g_stub.reportDir = reportDir;
	g_stub.ini = optionsIni;
	*line = g_stub.line;
	return g_stub.result;
}

void Reset(bool result, const std::string& line)
{
	g_log.clear();
	g_flushes = 0;
	g_order.clear();
	g_stub = Stub();
	g_stub.calls = 0;
	g_stub.result = result;
	g_stub.line = line;
}

std::string U8(const std::wstring& w) { return ProxySession::Utf8(w); }

bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::string ReadAll(const std::wstring& p)
{
	std::string out;
	FILE* f = NULL;
	if (_wfopen_s(&f, p.c_str(), L"rb") != 0 || !f) return out;
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
	fclose(f);
	return out;
}

void SetConfigIni(const std::wstring& path) { SetEnvironmentVariableW(L"VPPROXY_TEST_CONFIG_INI", path.c_str()); }

ProxyReport::Input MakeInput(const char* stage)
{
	ProxyReport::Input in;
	in.stage = stage;
	in.code = "test-code";
	in.details.push_back("the check's line (test)");
	in.details.push_back("non-fatal: a test of the shared tail; the game goes on");
	in.d33 = false;
	in.nonFatal = true;
	in.summary = std::string("The patch could not do a test part (") + stage + ": test-code); the game goes on.";
	in.patch = "report_nonfatal_unit (ticket 5414)";
	in.session.push_back("session line (test)");
	return in;
}

std::string Joined(const std::vector<std::string>& v)
{
	std::string s;
	for (size_t i = 0; i < v.size(); ++i) s += (i ? " | " : "") + v[i];
	return s;
}

bool AllPrefixed(const std::vector<std::string>& v, const std::string& prefix)
{
	for (size_t i = 0; i < v.size(); ++i)
		if (v[i].compare(0, prefix.size() + 2, prefix + ": ") != 0) return false;
	return !v.empty();
}

// ---- the inline tail every caller had before ticket 5414 (verbatim but for the log call and the parameters) ----------
// proxy_combat_hold.cpp, proxy_sound_exec.cpp, proxy_effect_player.cpp, proxy_route_s.cpp ReportThread and
// proxy_ui_bridge_rt.cpp WriteUiDrawReport at main 7793b15c2, from "std::wstring root, dir;" to the last log line; the
// caller's flush after it (ProxyRtInt::LogFlush: the four route S parts; none: uidraw).
void LegacyLog(const char* fmt, ...)
{
	char buf[8192];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	LogTo(buf);
}

bool LegacyTail(const ProxyReport::Input& in, const std::string& proxyDir, bool iniFound, const std::string& iniPath,
                const char* prefix, const char* popupFailed, bool flush)
{
	std::wstring root, dir;
	std::vector<std::string> lines;
	if (!ProxyReport::Root(&root))
		lines.push_back("report: FAILED: the Documents folder could not be found; no report");
	else
		ProxyReport::Write(in, root, &dir, &lines);
	for (size_t i = 0; i < lines.size(); ++i) LegacyLog("%s: %s", prefix, lines[i].c_str());
	if (dir.empty()) dir = root;
	std::string helperLine;
	const bool started = StubStart(ProxySession::Widen(proxyDir), L"popup", dir,
	                               iniFound ? ProxySession::Widen(iniPath) : std::wstring(), &helperLine);
	LegacyLog("%s: %s%s; the game goes on (non-fatal)", prefix, started ? "" : popupFailed,
	          ProxyReport::Scrub(helperLine).c_str());
	if (flush) Flush();
	return started;
}

// Ticket 5510: proxy_route_s.cpp ReportThread's tail at main 7bcb6df51, verbatim but for the log call, the flush, the helper's
// start and the parameters: since ticket 5928 it ends before the popup when the report has no box of its own.
const char* const kNoBoxLine = "no box of its own: the 64-bit server does not run at this writing; the box of its end follows, or "
                               "the game closes on purpose (ticket 5928)";
bool LegacyRouteS(const ProxyReport::Input& in, const std::string& proxyDir, bool iniFound, const std::string& iniPath)
{
	std::wstring root, dir;
	std::vector<std::string> lines;
	if (!ProxyReport::Root(&root))
		lines.push_back("report: FAILED: the Documents folder could not be found; no report");
	else
		ProxyReport::Write(in, root, &dir, &lines);
	for (size_t i = 0; i < lines.size(); ++i) LegacyLog("route S: %s", lines[i].c_str());
	if (dir.empty()) dir = root;
	if (in.noBox)
	{
		LegacyLog("route S: no box of its own: the 64-bit server does not run at this writing; the box of its end "
		          "follows, or the game closes on purpose (ticket 5928)");
		Flush();
		return false;
	}
	std::string helperLine;
	const bool started = StubStart(ProxySession::Widen(proxyDir), L"popup", dir,
	                               iniFound ? ProxySession::Widen(iniPath) : std::wstring(), &helperLine);
	LegacyLog("route S: %s%s; the game goes on (non-fatal)", started ? "" : "the popup FAILED to start: ",
	          ProxyReport::Scrub(helperLine).c_str());
	Flush();
	return started;
}

// The one report folder under root ("" when there is not exactly one).
std::wstring OnlyFolder(const std::wstring& root)
{
	std::wstring found;
	int n = 0;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return found;
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
			continue;
		++n;
		found = root + L"\\" + fd.cFileName;
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	return n == 1 ? found : std::wstring();
}

std::vector<std::string> Replaced(const std::vector<std::string>& v, const std::string& from, const std::string& to)
{
	std::vector<std::string> out(v);
	if (from.empty()) return out;
	for (size_t i = 0; i < out.size(); ++i)
	{
		size_t at = 0;
		while ((at = out[i].find(from, at)) != std::string::npos)
		{
			out[i].replace(at, from.size(), to);
			at += to.size();
		}
	}
	return out;
}

// ---- stuck (ticket 5945) -----------------------------------------------------------------------------------------------
// One Write on a thread of its own, so that a wait without end is seen from outside.
struct Job
{
	ProxyReport::Input in;
	std::wstring root, dir;
	std::vector<std::string> lines;
	bool ok, threw, faults, forget;
	DWORD ms;
	HANDLE thread;
	Job* inFilter;   // faults: the report written from the exception filter, on the same thread
	Job() : ok(false), threw(false), faults(false), forget(false), ms(0), thread(NULL), inFilter(NULL) {}
};

void RunWrite(Job* j)
{
	const DWORD t0 = GetTickCount();
	j->ok = ProxyReport::Write(j->in, j->root, &j->dir, &j->lines);
	j->ms = GetTickCount() - t0;
}

int FilterWrites(Job* j)
{
	RunWrite(j->inFilter);
	return EXCEPTION_EXECUTE_HANDLER;
}

void NullDirWrite(Job* j) { ProxyReport::Write(j->in, j->root, NULL, &j->lines); }   // faults with the turn taken

void FaultingWrite(Job* j)
{
	__try
	{
		NullDirWrite(j);
	}
	__except (FilterWrites(j))
	{
		j->threw = true;
	}
}

DWORD WINAPI JobThread(LPVOID p)
{
	Job* j = (Job*)p;
	if (j->forget)
		ProxyReport::ForgetCarriedForTest();
	else if (j->faults)
		FaultingWrite(j);
	else
	{
		try
		{
			RunWrite(j);
		}
		catch (const std::bad_alloc&)
		{
			j->threw = true;
		}
	}
	return 0;
}

const DWORD kLimitMs = 15000;   // far above the writer's own bound (5 s); a job past it is left behind and never freed

Job* NewJob(const std::wstring& root, const char* code)
{
	Job* j = new Job;
	j->in = MakeInput("route-s");
	j->in.code = code;
	j->root = root;
	return j;
}
void StartJob(Job* j) { j->thread = CreateThread(NULL, 0, JobThread, j, 0, NULL); }
bool Ended(Job* j) { return j->thread && WaitForSingleObject(j->thread, kLimitMs) == WAIT_OBJECT_0; }
bool Forget()
{
	Job* j = new Job;
	j->forget = true;
	StartJob(j);
	return Ended(j);
}

// A pipe that gives one byte and no more: a report that hashes it waits in ReadFile until the pipe is closed. It has no buffer, so
// the byte's write ends only when the report has read it: by then the hashing has its library and its memory, and the report's
// thread goes back into ReadFile holding neither the loader's lock nor the heap's. (Ended before that, as this test did at first, it
// took one of them with it: the test's own next step stood still, 2026-12-22.)
struct Pipe
{
	HANDLE h, ev, wrote;
	OVERLAPPED ov, wov;
	std::string name;
	explicit Pipe(int n)
	{
		char b[100];
		_snprintf_s(b, sizeof(b), _TRUNCATE, "\\\\.\\pipe\\c5-report-5945-%lu-%d", GetCurrentProcessId(), n);
		name = b;
		h = CreateNamedPipeA(b, PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 0, 0, 0, NULL);
		memset(&ov, 0, sizeof(ov));
		memset(&wov, 0, sizeof(wov));
		ev = CreateEventW(NULL, TRUE, FALSE, NULL);
		wrote = CreateEventW(NULL, TRUE, FALSE, NULL);
		ov.hEvent = ev;
		wov.hEvent = wrote;
		if (ConnectNamedPipe(h, &ov) || GetLastError() == ERROR_PIPE_CONNECTED) SetEvent(ev);
	}
	bool Reached()
	{
		if (WaitForSingleObject(ev, kLimitMs) != WAIT_OBJECT_0) return false;
		if (!WriteFile(h, "x", 1, NULL, &wov) && GetLastError() != ERROR_IO_PENDING) return false;
		if (WaitForSingleObject(wrote, kLimitMs) != WAIT_OBJECT_0) return false;
		Sleep(200);   // from the byte back into ReadFile: one hash call
		return true;
	}
	void Close() { CloseHandle(h); }
};

Job* Holder(const std::wstring& root, const char* code, const Pipe& pipe)
{
	Job* j = NewJob(root, code);
	j->in.noBox = true;
	ProxyReport::Hashed hh;
	hh.label = "a file that is never read to its end";
	hh.path = pipe.name;
	j->in.hashes.push_back(hh);
	StartJob(j);
	return j;
}

bool Has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
const char* const kStuckNote = "another report of this game was not finished";

// The second report of a stuck one: written, whole, in a folder of its own, with one line that says so.
void CheckSecond(const char* tag, Job* j, bool ended)
{
	const std::string t = std::string("stuck (") + tag + "): ";
	Check(t + "the second report ends by itself", ended, "still waiting after the test's limit");
	if (!ended) return;
	const std::string rep = ReadAll(j->dir + L"\\report.txt");
	Check(t + "it is written whole", j->ok && Has(rep, ("code: " + j->in.code).c_str()) && Has(rep, "[left out]"), rep.substr(0, 400));
	int said = 0;
	for (size_t i = 0; i < j->lines.size(); ++i) said += Has(j->lines[i], kStuckNote) ? 1 : 0;
	Check(t + "one line says so in the log, one in report.txt", said == 1 && Has(rep, kStuckNote), Joined(j->lines));
}

// The last resort: the whole program ends by itself (test_report_nonfatal.py would wait 300 s). No heap, no loader: either may be
// the thing that stands still.
DWORD WINAPI Watchdog(LPVOID)
{
	Sleep(240000);
	static const char kText[] = "FAIL watchdog: the test did not end within 240 s\r\n";
	DWORD n = 0;
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), kText, (DWORD)sizeof(kText) - 1, &n, NULL);
	TerminateProcess(GetCurrentProcess(), 3);
	return 0;
}

const char* const kProxyDir = "C:\\fake proxy dir 5414";
const char* const kIni = "C:\\fake proxy dir 5414\\vpproxy.ini";
}  // namespace

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		printf("usage: report_nonfatal_unit.exe <empty work dir>\n");
		return 2;
	}
	CloseHandle(CreateThread(NULL, 0, Watchdog, NULL, 0, NULL));
	const std::wstring work = ProxySession::Widen(argv[1]);
	CreateDirectoryW(work.c_str(), NULL);

	// ---- written ------------------------------------------------------------------------------------------------------
	{
		const std::wstring base = work + L"\\written";
		CreateDirectoryW(base.c_str(), NULL);
		SetConfigIni(base + L"\\config.ini");
		Reset(true, "helper: started (stub)");
		const ProxyReport::NonFatalSink sink = {"uidraw", "FAILED: ", LogTo, NULL, StubStart};
		const bool r = ProxyReport::ReportNonFatal(MakeInput("uidraw"), kProxyDir, kIni, sink);
		const std::wstring root = base + L"\\VP64\\reports";
		Check("written: returns true (the popup started)", r);
		Check("written: the helper started once", g_stub.calls == 1, Joined(g_log));
		Check("written: verb popup", g_stub.verb == L"popup", U8(g_stub.verb));
		Check("written: the proxy folder widened", g_stub.proxyDir == ProxySession::Widen(kProxyDir), U8(g_stub.proxyDir));
		Check("written: the options file widened", g_stub.ini == ProxySession::Widen(kIni), U8(g_stub.ini));
		Check("written: the report folder is under Root()",
		      g_stub.reportDir.size() > root.size() && g_stub.reportDir.compare(0, root.size() + 1, root + L"\\") == 0,
		      U8(g_stub.reportDir));
		Check("written: report.txt and popup-summary.txt in it",
		      Exists(g_stub.reportDir + L"\\report.txt") && Exists(g_stub.reportDir + L"\\popup-summary.txt"));
		const std::string rep = ReadAll(g_stub.reportDir + L"\\report.txt");
		Check("written: report.txt names the stage and the code",
		      rep.find("stage: uidraw") != std::string::npos && rep.find("test-code") != std::string::npos, rep.substr(0, 400));
		Check("written: report.txt has the non-fatal paragraph",
		      rep.find("A part of the 64-bit patch could not do its work") != std::string::npos, rep.substr(0, 400));
		Check("written: popup-summary.txt is the summary",
		      ReadAll(g_stub.reportDir + L"\\popup-summary.txt").find("The patch could not do a test part (uidraw: test-code)") == 0);
		Check("written: every line carries \"uidraw: \"", AllPrefixed(g_log, "uidraw"), Joined(g_log));
		bool sawWritten = false;
		for (size_t i = 0; i < g_log.size(); ++i)
			if (g_log[i].find("uidraw: report: written to ") == 0) sawWritten = true;
		Check("written: the line \"uidraw: report: written to ...\"", sawWritten, Joined(g_log));
		Check("written: the last line", !g_log.empty() &&
		      g_log.back() == "uidraw: helper: started (stub); the game goes on (non-fatal)", Joined(g_log));
		Check("written: no flush without a flush hook", g_flushes == 0);
	}

	// ---- failed -------------------------------------------------------------------------------------------------------
	{
		const std::wstring base = work + L"\\failed";
		CreateDirectoryW(base.c_str(), NULL);
		SetConfigIni(base + L"\\config.ini");
		Reset(false, "helper: X does not exist: not started (stub)");
		const ProxyReport::NonFatalSink sink = {"combat hold", "the popup FAILED to start: ", LogTo, Flush, StubStart};
		const bool r = ProxyReport::ReportNonFatal(MakeInput("combat-hold"), kProxyDir, "", sink);
		Check("failed: returns false (the popup did not start)", !r);
		Check("failed: the last line names the failure", !g_log.empty() &&
		      g_log.back() == "combat hold: the popup FAILED to start: helper: X does not exist: not started (stub); the game "
		                      "goes on (non-fatal)", Joined(g_log));
		Check("failed: no options file: the helper gets \"\"", g_stub.ini.empty(), U8(g_stub.ini));
		Check("failed: one flush, after the last line", g_flushes == 1);
		Check("failed: every line carries \"combat hold: \"", AllPrefixed(g_log, "combat hold"), Joined(g_log));
	}

	// ---- noroot -------------------------------------------------------------------------------------------------------
	{
		SetConfigIni(L"config.ini");   // no folder in it: Root() cannot form a path
		Reset(true, "helper: started (stub)");
		const ProxyReport::NonFatalSink sink = {"sound exec", "the popup FAILED to start: ", LogTo, Flush, StubStart};
		ProxyReport::ReportNonFatal(MakeInput("sound-exec"), kProxyDir, kIni, sink);
		Check("noroot: two lines: the FAILED line, then the helper's", g_log.size() == 2 &&
		      g_log[0] == "sound exec: report: FAILED: the Documents folder could not be found; no report" &&
		      g_log[1] == "sound exec: helper: started (stub); the game goes on (non-fatal)", Joined(g_log));
		Check("noroot: the helper still starts, on \"\"", g_stub.calls == 1 && g_stub.reportDir.empty(), U8(g_stub.reportDir));
	}

	// ---- scrub --------------------------------------------------------------------------------------------------------
	{
		wchar_t prof[MAX_PATH * 2];
		const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH * 2);
		if (n > 3 && n < MAX_PATH * 2)
		{
			const std::wstring base = work + L"\\scrub";
			CreateDirectoryW(base.c_str(), NULL);
			SetConfigIni(base + L"\\config.ini");
			Reset(false, "helper: " + U8(prof) + "\\Desktop\\vp64helper.exe does not exist (stub)");
			const ProxyReport::NonFatalSink sink = {"effect player", "the popup FAILED to start: ", LogTo, Flush, StubStart};
			ProxyReport::ReportNonFatal(MakeInput("effect-player"), kProxyDir, kIni, sink);
			const std::string last = g_log.empty() ? std::string() : g_log.back();
			Check("scrub: the helper's line is scrubbed (%USERPROFILE%, not the profile folder)",
			      last.find("helper: %USERPROFILE%\\Desktop\\vp64helper.exe does not exist (stub)") != std::string::npos &&
			          last.find(U8(prof)) == std::string::npos,
			      "the last line has the profile folder or lacks %USERPROFILE%");
		}
		else
			Check("scrub: USERPROFILE is set", false);
	}

	// ---- default ------------------------------------------------------------------------------------------------------
	{
		const std::wstring base = work + L"\\default";
		CreateDirectoryW(base.c_str(), NULL);
		SetConfigIni(base + L"\\config.ini");
		Reset(true, "unused");
		const std::string noHelper = U8(base) + "\\no proxy here";
		const ProxyReport::NonFatalSink sink = {"route S", "the popup FAILED to start: ", LogTo, Flush, NULL};
		const bool r = ProxyReport::ReportNonFatal(MakeInput("route-s"), noHelper, "", sink);
		const std::string last = g_log.empty() ? std::string() : g_log.back();
		Check("default (negative): ProxySession::StartHelper refuses a folder without vp64helper.exe", !r && g_stub.calls == 0,
		      Joined(g_log));
		Check("default: its line, scrubbed, after \"the popup FAILED to start: \"",
		      last.find("route S: the popup FAILED to start: helper: ") == 0 &&
		          last.find("does not exist: not started (no popup; the report and the log line remain); the game goes on "
		                    "(non-fatal)") != std::string::npos,
		      last);
	}

	// ---- forced -------------------------------------------------------------------------------------------------------
	{
		const std::wstring base = work + L"\\forced";
		CreateDirectoryW(base.c_str(), NULL);
		SetConfigIni(base + L"\\config.ini");
		Reset(true, "helper: started (stub)");
		ProxyReport::Input in = MakeInput("uidraw");
		in.nonFatal = false;
		in.d33 = true;
		const ProxyReport::NonFatalSink sink = {"uidraw", "FAILED: ", LogTo, NULL, StubStart};
		ProxyReport::ReportNonFatal(in, kProxyDir, kIni, sink);
		const std::string rep = ReadAll(g_stub.reportDir + L"\\report.txt");
		Check("forced: nonFatal false, d33 true in: the report is still the non-fatal one",
		      rep.find("A part of the 64-bit patch could not do its work") != std::string::npos, rep.substr(0, 400));
	}

	// ---- part (ticket 5869) --------------------------------------------------------------------------------------------
	{
		struct Case
		{
			const char* name;
			const char* stage;
			const char* part;
			bool nonFatal, d33, bootEnded, want;
		};
		const Case cases[] = {
			{"the fights", "route-s", "its own way of showing the fights", true, false, false, true},
			{"the pacing options (nonFatal not set)", "pacing", "its faster AI turns", false, false, false, true},
			{"none named", "route-s", "", true, false, false, false},
			{"a patch session that ended (d33)", "route-s", "its own way of showing the fights", false, true, false, false},
			{"a boot that ended the game", "handshake", "its own way of showing the fights", false, false, true, false},
		};
		for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
		{
			const Case& c = cases[i];
			ProxyReport::Input in = MakeInput(c.stage);
			in.stoppedPart = c.part;
			in.nonFatal = c.nonFatal;
			in.d33 = c.d33;
			in.bootEnded = c.bootEnded;
			std::wstring dir;
			std::vector<std::string> lines;
			ProxyReport::Write(in, work + L"\\part", &dir, &lines);
			const std::string rep = ReadAll(dir + L"\\report.txt");
			const std::string line = std::string("\r\nstopped part: ") + c.part + "\r\n";
			const size_t at = rep.find("stopped part:"), failure = rep.find("[failure]"), next = rep.find("\r\n[patch]");
			Check(std::string("part (") + c.name + "): " + (c.want ? "one line under [failure]" : "no line"),
			      !rep.empty() && (c.want ? rep.find(line) + 2 == at && at > failure && at < next &&
			                                    rep.find("stopped part:", at + 1) == std::string::npos
			                              : at == std::string::npos),
			      rep.substr(0, 900));
			Check(std::string("part (") + c.name + "): the paragraph of a part only for a part",
			      (rep.find("A part of the 64-bit patch could not do its work") != std::string::npos) == (c.want || c.nonFatal),
			      rep.substr(0, 400));
		}
	}

	// ---- legacy: the same lines as the inline tail of every caller ------------------------------------------------------
	{
		struct Caller
		{
			const char* stage;
			const char* prefix;
			const char* popupFailed;
			bool flush;
		};
		const Caller callers[] = {
			{"uidraw", "uidraw", "FAILED: ", false},                                  // proxy_ui_bridge_rt.cpp
			{"combat-hold", "combat hold", "the popup FAILED to start: ", true},      // proxy_combat_hold.cpp
			{"sound-exec", "sound exec", "the popup FAILED to start: ", true},        // proxy_sound_exec.cpp
			{"effect-player", "effect player", "the popup FAILED to start: ", true},  // proxy_effect_player.cpp
			{"route-s", "route S", "the popup FAILED to start: ", true},              // proxy_route_s.cpp
		};
		for (size_t c = 0; c < sizeof(callers) / sizeof(callers[0]); ++c)
			for (int mode = 0; mode < 3; ++mode)   // 0 started, 1 not started, 2 no Root (started)
			{
				const Caller& k = callers[c];
				const bool started = mode != 1;
				const bool iniFound = (c % 2) == 0;
				char tag[200];
				_snprintf_s(tag, sizeof(tag), _TRUNCATE, "legacy %s %s", k.stage,
				            mode == 0 ? "started" : mode == 1 ? "not started" : "no Root");
				const std::wstring base = work + L"\\legacy-" + ProxySession::Widen(k.stage) + (mode == 0 ? L"-a" : mode == 1 ? L"-b" : L"-c");
				CreateDirectoryW(base.c_str(), NULL);
				SetConfigIni(mode == 2 ? std::wstring(L"config.ini") : base + L"\\config.ini");
				const ProxyReport::Input in = MakeInput(k.stage);
				const std::string helperLine = started ? "helper: started (stub)" : "helper: refused (stub)";

				Reset(started, helperLine);
				const bool rOld = LegacyTail(in, kProxyDir, iniFound, kIni, k.prefix, k.popupFailed, k.flush);
				const std::vector<std::string> oldLog = Replaced(g_log, U8(g_stub.reportDir), "<DIR>");
				const int oldFlushes = g_flushes;
				const Stub oldStub = g_stub;

				Reset(started, helperLine);
				const ProxyReport::NonFatalSink sink = {k.prefix, k.popupFailed, LogTo, k.flush ? Flush : NULL, StubStart};
				const bool rNew = ProxyReport::ReportNonFatal(in, kProxyDir, iniFound ? kIni : "", sink);
				const std::vector<std::string> newLog = Replaced(g_log, U8(g_stub.reportDir), "<DIR>");

				Check(std::string(tag) + ": the same log lines", oldLog == newLog,
				      "old: " + Joined(oldLog) + " || new: " + Joined(newLog));
				Check(std::string(tag) + ": the same result, flushes and helper arguments",
				      rOld == rNew && oldFlushes == g_flushes && oldStub.calls == g_stub.calls &&
				          oldStub.verb == g_stub.verb && oldStub.proxyDir == g_stub.proxyDir && oldStub.ini == g_stub.ini &&
				          (mode == 2 ? (oldStub.reportDir.empty() && g_stub.reportDir.empty())
				                     : (!oldStub.reportDir.empty() && !g_stub.reportDir.empty())),
				      U8(oldStub.reportDir) + " / " + U8(g_stub.reportDir));
			}
	}

	// ---- legacy route S: with and without a box (ticket 5510) ----------------------------------------------------------
	for (int box = 0; box < 2; ++box)
		for (int mode = 0; mode < 3; ++mode)   // 0 the popup would start, 1 it would not, 2 no Root
		{
			char tag[100], dirs[2][60];
			_snprintf_s(tag, sizeof(tag), _TRUNCATE, "legacy route-s %s, %s", box ? "with a box" : "no box",
			            mode == 0 ? "started" : mode == 1 ? "not started" : "no Root");
			struct Seen
			{
				std::vector<std::string> log;
				std::string order, report, summary;
				bool result;
				Stub stub;
			} seen[2];
			for (int k = 0; k < 2; ++k)   // 0 the old tail, 1 the shared one; a config folder of its own each
			{
				_snprintf_s(dirs[k], sizeof(dirs[k]), _TRUNCATE, "\\legacy-rs-%d%d-%d", box, mode, k);
				const std::wstring base = work + ProxySession::Widen(dirs[k]);
				CreateDirectoryW(base.c_str(), NULL);
				SetConfigIni(mode == 2 ? std::wstring(L"config.ini") : base + L"\\config.ini");
				ProxyReport::ForgetCarriedForTest();
				Reset(mode != 1, mode != 1 ? "helper: started (stub)" : "helper: refused (stub)");
				ProxyReport::Input in = MakeInput("route-s");
				in.noBox = box == 0;
				const ProxyReport::NonFatalSink sink = {"route S", "the popup FAILED to start: ", LogTo, Flush, StubStart, kNoBoxLine};
				seen[k].result = k == 0 ? LegacyRouteS(in, kProxyDir, true, kIni)
				                        : ProxyReport::ReportNonFatal(in, kProxyDir, kIni, sink);
				const std::wstring folder = OnlyFolder(base + L"\\VP64\\reports");
				seen[k].log = Replaced(Replaced(g_log, U8(folder), "<DIR>"), ProxyReport::Scrub(U8(folder)), "<DIR>");
				seen[k].order = g_order;
				seen[k].stub = g_stub;
				seen[k].report = folder.empty() ? std::string("none") : std::string(Exists(folder + L"\\report.txt") ? "report" : "?");
				seen[k].summary = folder.empty() ? std::string() : ReadAll(folder + L"\\popup-summary.txt");
			}
			Check(std::string(tag) + ": the same log lines", seen[0].log == seen[1].log && !seen[1].log.empty(),
			      "old: " + Joined(seen[0].log) + " || new: " + Joined(seen[1].log));
			Check(std::string(tag) + ": the same order of lines, popup and flush", seen[0].order == seen[1].order,
			      "old: " + seen[0].order + " new: " + seen[1].order);
			Check(std::string(tag) + ": the same result, report and helper arguments",
			      seen[0].result == seen[1].result && seen[0].report == seen[1].report && seen[0].summary == seen[1].summary &&
			          seen[1].report == (mode == 2 ? "none" : "report") && seen[0].stub.calls == seen[1].stub.calls &&
			          seen[0].stub.verb == seen[1].stub.verb && seen[0].stub.proxyDir == seen[1].stub.proxyDir &&
			          seen[0].stub.ini == seen[1].stub.ini && seen[0].stub.reportDir.empty() == seen[1].stub.reportDir.empty(),
			      seen[0].report + " / " + seen[1].report);
			const std::string& o = seen[1].order;
			if (box)
				Check(std::string(tag) + ": the popup is asked for once, then one line and one flush",
				      seen[1].stub.calls == 1 && o.size() >= 4 && o.compare(o.size() - 3, 3, "SLF") == 0, o);
			else
				Check(std::string(tag) + ": no popup; the no-box line is the last one, then one flush",
				      seen[1].stub.calls == 0 && !seen[1].result && o.size() >= 3 && o == std::string(o.size() - 1, 'L') + "F" &&
				          seen[1].log.back() == std::string("route S: ") + kNoBoxLine,
				      o + " " + Joined(seen[1].log));
		}

	// ---- carry (ticket 5928) -------------------------------------------------------------------------------------------
	{
		const std::wstring root = work + L"\\carry";
		CreateDirectoryW(root.c_str(), NULL);
		struct W
		{
			static std::wstring One(const std::wstring& r, const char* stage, const char* code, bool noBox)
			{
				ProxyReport::Input in = MakeInput(stage);
				in.code = code;
				in.noBox = noBox;
				in.nonFatal = noBox;
				std::wstring dir;
				std::vector<std::string> lines;
				ProxyReport::Write(in, r, &dir, &lines);
				g_log = lines;
				return dir;
			}
		};
		// route S without a box first, then the box of the server's end: the box's folder holds route S's report.txt
		ProxyReport::ForgetCarriedForTest();
		const std::wstring rs = W::One(root, "route-s", "route-s-server-died", true);
		const std::wstring death = W::One(root, "server-death", "Disconnected", false);
		const std::string rsRep = ReadAll(rs + L"\\report.txt");
		const std::wstring carried = death + L"\\earlier-report-" + rs.substr(rs.find_last_of(L'\\') + 1) + L".txt";
		Check("carry: route S's report.txt is written in its own folder", rsRep.find("code: route-s-server-died") != std::string::npos,
		      rsRep.substr(0, 400));
		Check("carry: the server-death folder holds it byte for byte as earlier-report-<its folder>.txt",
		      !rsRep.empty() && ReadAll(carried) == rsRep, U8(carried));
		const std::string deathRep = ReadAll(death + L"\\report.txt");
		Check("carry: the server-death report.txt lists it under [attachments]",
		      deathRep.find("earlier-report-" + U8(rs.substr(rs.find_last_of(L'\\') + 1)) + ".txt: the report written before "
		                    "this one in this game, which opened no box of its own") != std::string::npos &&
		          deathRep.find("earlier-report-") > deathRep.find("[attachments]"),
		      deathRep.substr(deathRep.find("[attachments]") == std::string::npos ? 0 : deathRep.find("[attachments]"), 600));
		const std::wstring death2 = W::One(root, "server-death", "Disconnected", false);
		Check("carry: a second report with a box gets it too",
		      ReadAll(death2 + L"\\earlier-report-" + rs.substr(rs.find_last_of(L'\\') + 1) + L".txt") == rsRep);
		// the box of the server's end first (the two reports race), then route S without a box: the box's folder gets it
		ProxyReport::ForgetCarriedForTest();
		const std::wstring death3 = W::One(root, "server-death", "Disconnected", false);
		const std::wstring rs2 = W::One(root, "route-s", "route-s-server-died", true);
		const std::wstring later = death3 + L"\\later-report-" + rs2.substr(rs2.find_last_of(L'\\') + 1) + L".txt";
		const std::string rs2Rep = ReadAll(rs2 + L"\\report.txt");
		Check("carry: the box written first gets it as later-report-<its folder>.txt, byte for byte",
		      !rs2Rep.empty() && ReadAll(later) == rs2Rep, U8(later));
		bool logged = false;
		for (size_t i = 0; i < g_log.size(); ++i)
			if (g_log[i].find("report: no box of its own: report.txt copied as later-report-") == 0) logged = true;
		Check("carry: Write's line names the copy", logged, Joined(g_log));
		// negatives: two reports with a box carry nothing; a report without a box carries no other report without a box
		ProxyReport::ForgetCarriedForTest();
		const std::wstring a = W::One(root, "uidraw", "test-code", false);
		const std::wstring b = W::One(root, "server-death", "Disconnected", false);
		const std::wstring n1 = W::One(root, "route-s", "route-s-watchdog", true);
		const std::wstring n2 = W::One(root, "route-s", "route-s-server-died", true);
		struct L
		{
			static int Carried(const std::wstring& d)
			{
				int n = 0;
				const wchar_t* const pats[] = {L"\\earlier-report-*", L"\\later-report-*"};
				for (int k = 0; k < 2; ++k)
				{
					WIN32_FIND_DATAW fd;
					HANDLE h = FindFirstFileW((d + pats[k]).c_str(), &fd);
					if (h == INVALID_HANDLE_VALUE) continue;
					do
						++n;
					while (FindNextFileW(h, &fd));
					FindClose(h);
				}
				return n;
			}
		};
		Check("carry (negative): reports with a box carry nothing between them", L::Carried(a) == 0,
		      U8(a));
		Check("carry (negative): a report without a box gets no copy of another one",
		      L::Carried(n1) == 0 && L::Carried(n2) == 0, U8(n1) + " / " + U8(n2));
		Check("carry: the newest box before them gets both, the older box none", L::Carried(b) == 2,
		      U8(b));
		ProxyReport::ForgetCarriedForTest();
	}

	// ---- stuck (ticket 5945) -------------------------------------------------------------------------------------------
	{
		const std::wstring root = work + L"\\stuck";
		CreateDirectoryW(root.c_str(), NULL);
		// the holder lives and is slow: the second report takes its own way, the first one is finished undamaged after it
		{
			Pipe pipe(1);
			Job* first = Holder(root, "first-alive", pipe);
			Check("stuck (alive): the first report is inside Write", pipe.Reached());
			Job* second = NewJob(root, "second-alive");
			StartJob(second);
			CheckSecond("alive", second, Ended(second));
			pipe.Close();
			const bool done = Ended(first);
			const std::string rep = ReadAll(first->dir + L"\\report.txt");
			Check("stuck (alive): the first report is then finished, whole and without a word of the second",
			      done && first->ok && Has(rep, "code: first-alive") && Has(rep, "[left out]") && !Has(rep, "second-alive") &&
			          !Has(rep, kStuckNote) && first->lines.size() == 1, Joined(first->lines));
			Check("stuck (alive): two folders", done && !first->dir.empty() && first->dir != second->dir, U8(first->dir));
			Job* third = NewJob(root, "third-alive");
			StartJob(third);
			const bool ended = Ended(third);
			Check("stuck (alive): the next report does not wait, and carries the first one byte for byte",
			      ended && third->ms < 2500 && !rep.empty() &&
			          ReadAll(third->dir + L"\\earlier-report-" + first->dir.substr(first->dir.find_last_of(L'\\') + 1) +
			                  L".txt") == rep, Joined(third->lines));
		}
#ifndef __SANITIZE_ADDRESS__
		// the address space is used up inside Write: std::bad_alloc is raised in it; since ticket 6048 Write catches it and ends
		// with a short report.txt (or a FAILED line when even that cannot be written), and the caller goes on
		{
			Check("stuck (bad_alloc): the writer is free before it", Forget());
			Job* first = NewJob(root, "first-bad-alloc");
			first->in.summary.assign(24 * 1024 * 1024, 'x');
			std::vector<void*> taken;
			taken.reserve(65536);
			for (SIZE_T n = 256u << 20; n >= (8u << 20); n /= 2)
				while (void* p = VirtualAlloc(NULL, n, MEM_RESERVE, PAGE_NOACCESS)) taken.push_back(p);
			StartJob(first);
			const bool ended = Ended(first);
			for (size_t i = 0; i < taken.size(); ++i) VirtualFree(taken[i], 0, MEM_RELEASE);
			const std::string firstLines = Joined(first->lines);
			Check("stuck (bad_alloc, ticket 6048): no exception leaves the first Write; it ends with a short report or a FAILED line",
			      ended && !first->threw &&
			          ((first->ok && firstLines.find("report: LOUD: not enough memory for the whole report") != std::string::npos) ||
			           (!first->ok && firstLines.find("report: FAILED: ") != std::string::npos)),
			      firstLines);
			Job* second = NewJob(root, "second-bad-alloc");
			StartJob(second);
			const bool ended2 = Ended(second);
			Check("stuck (bad_alloc): the second report is written at once", ended2 && second->ok && second->ms < 2500,
			      Joined(second->lines));
		}
#endif
		// a fault inside Write: the second report comes from the exception filter, on the thread that holds the writer
		{
			Check("stuck (same thread): the writer is free before it", Forget());
			Job* first = NewJob(root, "first-faults");
			first->faults = true;
			first->inFilter = NewJob(root, "second-same-thread");
			StartJob(first);
			const bool ended = Ended(first);
			CheckSecond("same thread", first->inFilter, ended);
			Check("stuck (same thread): without a wait", ended && first->threw && first->inFilter->ms < 2500);
		}
		// the holder's thread is ended by the system (a process's exit ends every other thread)
		{
			Check("stuck (ended thread): the writer is free before it", Forget());
			Pipe pipe(2);
			Job* first = Holder(root, "first-ended", pipe);
			Check("stuck (ended thread): the first report is inside Write", pipe.Reached());
			TerminateThread(first->thread, 1);
			WaitForSingleObject(first->thread, kLimitMs);
			Job* second = NewJob(root, "second-ended");
			StartJob(second);
			CheckSecond("ended thread", second, Ended(second));
			pipe.Close();
		}
	}

	SetEnvironmentVariableW(L"VPPROXY_TEST_CONFIG_INI", NULL);
	printf("report_nonfatal_unit: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail ? 1 : 0;
}
