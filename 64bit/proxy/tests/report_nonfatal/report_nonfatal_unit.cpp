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
//   legacy-*      the log lines and flushes are the same as the inline tail every caller had before 5414 (a verbatim
//                 copy below, LegacyTail) for each caller's prefix and popup text, started and not, and with no Root
// Prints "ok   <name>" / "FAIL <name> [detail]" and "report_nonfatal_unit: P/N checks passed"; exit 0 when all pass.
#include "proxy_report.h"
#include "proxy_session.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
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
void LogTo(const char* line) { g_log.push_back(line ? line : "(null)"); }
void Flush() { ++g_flushes; }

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
	g_log.push_back(buf);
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

	SetEnvironmentVariableW(L"VPPROXY_TEST_CONFIG_INI", NULL);
	printf("report_nonfatal_unit: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail ? 1 : 0;
}
