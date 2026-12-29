// options_boot_test.cpp - offline test of ticket 0624 (proxy/src/proxy_options.cpp, proxy_options.h): the release's
// option set, the options file created with it in a D33 session, the existing file that lacks keys, and the renderer
// guard; ticket 5668: the live path (TestLive). Built and run by test_options_boot.py with the proxy's toolchain and
// under MSVC ASan. Nothing of the game.
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   options_boot_test.exe <scratch dir> [-v] [--expect-fail]       (the new code)
//   options_boot_test.exe <scratch dir> --old [-v]                 (VP_OPTIONS_BOOT_OLD: main's OptionsBoot() before
//                                                                    0624, the reproduction: prints what it gives)
// Ends with "options_boot_test: N/M checks passed"; exit 0 when all pass.
#include "proxy_options.h"
#include "vp64_options.h"
#include "vp64_ini_writer.h"  // ticket 5668
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace ProxyRtInt
{
#ifdef VP_OPTIONS_BOOT_OLD
std::string OptionsBoot();
#else
std::string OptionsBoot(const std::string& x64Dir, bool d33, const std::string& sessionWhy);
std::string OptionsGuard(bool d33, const std::string& sessionWhy, bool writesServerCfg);
std::string CompositeGuard(bool d33, const std::string& sessionWhy, bool writesServerCfg, const char* refused);
#endif
const Vp64Opt::Options& ProxyOptions();

std::vector<std::string> g_lines;
bool g_verbose = false;
void (*g_onLine)(const char* line) = NULL;   // ticket 5731: a test looks at what is true when a line is logged
void Log(const char* fmt, ...)
{
	char buf[4096];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	g_lines.push_back(buf);
	if (g_onLine) g_onLine(buf);
	if (g_verbose) printf("    log| %s\n", buf);
}

// Ticket 5668: the post of a revision (proxy_update.cpp in the proxy): kept here, or refused g_postRefuse times.
std::vector<std::string> g_posts;
int g_postRefuse = 0;
bool PostLiveOptions(const unsigned char* p, unsigned n, std::string* why)
{
	if (g_postRefuse > 0)
	{
		--g_postRefuse;
		*why = "refused by the test";
		return false;
	}
	g_posts.push_back(std::string((const char*)p, n));
	return true;
}
}  // namespace ProxyRtInt

// ---------------------------------------------------------------------------------------------- ticket 5670 (the sinks)
// The proxy's apply step (proxy_live_apply.cpp) with the test's sinks: each call is recorded with the value and the two
// pacing companions it was handed; its result is g_sinkResult[id] (kApplied unless a test says otherwise). The network
// question answers g_net.
#ifndef VP_OPTIONS_BOOT_OLD
#include "proxy_live_apply.h"
namespace
{
struct SinkCall
{
	int id;              // Vp64Opt::Id, or -1 for WindowTitlePrefix
	int value;
	int skip, drain;     // inForce's AiSkipVisualDrain and AiDrainUnordered at the call
	std::string text;    // WindowTitlePrefix's value
};
std::vector<SinkCall> g_sinkCalls;
int g_sinkResult[Vp64Opt::kCount + 1];
int g_net = 0;
long g_netAsked = 0;

int Record(int id, int value, const Vp64Opt::Options& f, char* text, size_t cap)
{
	SinkCall c;
	c.id = id;
	c.value = value;
	c.skip = f.AiSkipVisualDrain();
	c.drain = f.AiDrainUnordered();
	g_sinkCalls.push_back(c);
	_snprintf_s(text, cap, _TRUNCATE, "the test's sink took %d", value);
	return g_sinkResult[id];
}
ProxyLive::WhyNot g_givenUpAs[Vp64Opt::kCount];   // ticket 5834: the sources' stand-in (proxy_live_sinks.cpp GivenUpNow)
}  // namespace

namespace ProxyLive
{
WhyNot GivenUpNow(Vp64Opt::Id id) { return g_givenUpAs[id]; }
int SinkAiUpdateTickMs(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kAiUpdateTickMs, v, f, t, c); }
int SinkAiSkipVisualDrain(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kAiSkipVisualDrain, v, f, t, c); }
int SinkAiDrainUnordered(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kAiDrainUnordered, v, f, t, c); }
int SinkPlotYieldsOneCrossing(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kPlotYieldsOneCrossing, v, f, t, c); }
int SinkMaxFrameRate(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kMaxFrameRate, v, f, t, c); }
int SinkModelCaptureStaging(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kModelCaptureStaging, v, f, t, c); }
int SinkFixSmoothWheel(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kFixSmoothWheel, v, f, t, c); }
int SinkWarSongsOnly(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kWarSongsOnly, v, f, t, c); }
int SinkExperimentBriefMovement(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kExperimentBriefMovement, v, f, t, c); }
int SinkFixMinimapUnexplored(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kFixMinimapUnexplored, v, f, t, c); }
int SinkServerMinimap(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kServerMinimap, v, f, t, c); }   // ticket 5729
int SinkServerPath(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kServerPath, v, f, t, c); }         // ticket 5729
int SinkServerArc(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kServerArc, v, f, t, c); }           // ticket 5729
int SinkServerFarmFields(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kServerFarmFields, v, f, t, c); }  // ticket 5732
int SinkServerUnits(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kServerUnits, v, f, t, c); }       // ticket 5730
int SinkServerCombat(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kServerCombat, v, f, t, c); }     // ticket 5731
int SinkLeaderWarThemeAtWar(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kLeaderWarThemeAtWar, v, f, t, c); }   // ticket 5924
int SinkFixMusicKeptSound(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kFixMusicKeptSound, v, f, t, c); }       // ticket 5924
int SinkEndTurnQuickTick(int v, const Vp64Opt::Options& f, char* t, size_t c) { return Record(Vp64Opt::kEndTurnQuickTick, v, f, t, c); }         // ticket 5645
int SinkWindowTitlePrefix(const char* v, char* t, size_t c)
{
	SinkCall k;
	k.id = -1;
	k.value = 0;
	k.skip = k.drain = 0;
	k.text = v;
	g_sinkCalls.push_back(k);
	_snprintf_s(t, c, _TRUNCATE, "the test's keeper took \"%s\"", v);
	return g_sinkResult[Vp64Opt::kCount];
}
int NetworkGame()
{
	++g_netAsked;
	return g_net;
}
}  // namespace ProxyLive
#endif

namespace
{
int g_pass = 0, g_total = 0;
bool g_expectFail = false;

bool Check(const char* name, bool ok, const std::string& detail = std::string())
{
	++g_total;
	if (ok)
		++g_pass;
	printf("%s %s\n", ok ? "ok  " : "FAIL", name);
	if (!ok && !detail.empty()) printf("  (%s)\n", detail.c_str());
	return ok;
}

std::string g_root;

std::wstring W(const std::string& s)
{
	wchar_t b[2048];
	MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, b, 2048);
	return b;
}

bool Exists(const std::string& p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::string ReadAll(const std::string& p)
{
	std::string t;
	FILE* f = NULL;
	if (fopen_s(&f, p.c_str(), "rb") != 0 || !f) return t;
	char b[4096];
	size_t n;
	while ((n = fread(b, 1, sizeof(b), f)) > 0) t.append(b, n);
	fclose(f);
	return t;
}

void WriteAll(const std::string& p, const std::string& t)
{
	FILE* f = NULL;
	if (fopen_s(&f, p.c_str(), "wb") == 0 && f)
	{
		fwrite(t.data(), 1, t.size(), f);
		fclose(f);
	}
}

std::string DefaultText()
{
	const size_t n = Vp64Opt::DefaultFileText(NULL, 0);
	std::string t(n + 1, '\0');
	Vp64Opt::DefaultFileText(&t[0], n + 1);
	t.resize(n);
	return t;
}

int CountWith(const char* needle)
{
	int n = 0;
	for (size_t i = 0; i < ProxyRtInt::g_lines.size(); ++i)
		if (ProxyRtInt::g_lines[i].find(needle) != std::string::npos) ++n;
	return n;
}

std::string LinesWith(const char* needle)
{
	std::string s;
	for (size_t i = 0; i < ProxyRtInt::g_lines.size(); ++i)
		if (ProxyRtInt::g_lines[i].find(needle) != std::string::npos) s += ProxyRtInt::g_lines[i] + " | ";
	return s;
}

bool Has(const std::string& hay, const char* needle) { return hay.find(needle) != std::string::npos; }

std::string Str(int v)
{
	char b[16];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "%d", v);
	return b;
}

// The first beta's option set as rc0b's descriptor names it (release-builds.md 4.3), sorted, CRLF, as
// build_installer.py writes VP64\release-options.txt.
const char kSet[] =
    "Performance\tAiDrainUnordered\t1\r\n"
    "Performance\tAiSkipVisualDrain\t1\r\n"
    "Performance\tAiUpdateTickMs\t0\r\n"
    "Performance\tHiddenEmbarks\t1\r\n"
    "Renderer\tServerArc\t0\r\n"
    "Renderer\tServerPath\t0\r\n"
    "Renderer\tServerUnits\t1\r\n";

struct Case
{
	std::string dir, opt, x64;
};

Case Prepare(const char* name, bool withSet, const char* setText = kSet)
{
	Case c;
	c.dir = g_root + "\\" + name;
	CreateDirectoryA(c.dir.c_str(), NULL);
	c.opt = c.dir + "\\VP64Options.ini";
	c.x64 = c.dir + "\\VP64";
	CreateDirectoryA(c.x64.c_str(), NULL);
	DeleteFileA(c.opt.c_str());
	DeleteFileA((c.x64 + "\\" VP64_RELEASE_SET_FILE).c_str());
	if (withSet) WriteAll(c.x64 + "\\" VP64_RELEASE_SET_FILE, setText);
	SetEnvironmentVariableA("VP64_OPTIONS", c.opt.c_str());
	SetCurrentDirectoryA(c.dir.c_str());  // the guard's test switch crashlogs\shell.helper is relative to the cwd
	ProxyRtInt::g_lines.clear();
	return c;
}

int Get(Vp64Opt::Id id) { return ProxyRtInt::ProxyOptions().value[id]; }
bool FromFile(Vp64Opt::Id id) { return ProxyRtInt::ProxyOptions().fromFile[id] != 0; }

#ifdef VP_OPTIONS_BOOT_OLD
// ---------------------------------------------------------------------------------------------- the reproduction
void Old()
{
	// A deleted file in what is, for the product, a D33 session: main's OptionsBoot has no notion of the session
	Case c = Prepare("old-deleted", true);
	ProxyRtInt::OptionsBoot();
	const std::string t = ReadAll(c.opt);
	printf("old: created: %s, bytes equal to DefaultFileText: %s\n", Exists(c.opt) ? "yes" : "no",
	       t == DefaultText() ? "yes" : "no");
	printf("old: ServerRenderer=%d ServerUnits=%d ServerCities=%d ServerLandmarks=%d HiddenEmbarks=%d AiSkipVisualDrain=%d "
	       "AiDrainUnordered=%d AiUpdateTickMs=%d\n",
	       Get(Vp64Opt::kServerRenderer), Get(Vp64Opt::kServerUnits), Get(Vp64Opt::kServerCities),
	       Get(Vp64Opt::kServerLandmarks), Get(Vp64Opt::kHiddenEmbarks), Get(Vp64Opt::kAiSkipVisualDrain),
	       Get(Vp64Opt::kAiDrainUnordered), Get(Vp64Opt::kAiUpdateTickMs));
	printf("old: LOUD lines: %d; lines naming the release set: %d\n", CountWith("LOUD"), CountWith("release"));
	for (size_t i = 0; i < ProxyRtInt::g_lines.size(); ++i)
		if (Has(ProxyRtInt::g_lines[i], "did not exist") || Has(ProxyRtInt::g_lines[i], "): read"))
			printf("old: log| %s\n", ProxyRtInt::g_lines[i].c_str());
	// ticket 4781 (D352): ServerUnits' table default is 1 since 2026-12-02 (was 0), so the re-created file gives 1 there;
	// with ServerRenderer 0 it still draws nothing
	Check("old (reproduction): the deleted file is re-created at the table's defaults: ServerRenderer 0 and every server "
	      "feature 0 but ServerUnits (default 1), with no LOUD line and no word of the release's set",
	      Exists(c.opt) && t == DefaultText() && Get(Vp64Opt::kServerRenderer) == 0 && Get(Vp64Opt::kServerUnits) == 1 &&
	          Get(Vp64Opt::kHiddenEmbarks) == 0 && Get(Vp64Opt::kAiSkipVisualDrain) == 0 && CountWith("LOUD") == 0 &&
	          CountWith("release") == 0);
	// An existing file of an older release (only ServerRenderer = 1, as vp64helper on writes it into a fresh file)
	c = Prepare("old-older-file", true);
	WriteAll(c.opt, "[Renderer]\r\nServerRenderer = 1\r\n");
	ProxyRtInt::OptionsBoot();
	printf("old: older file: ServerRenderer=%d ServerUnits=%d HiddenEmbarks=%d AiSkipVisualDrain=%d; lines naming a "
	       "missing key: %d\n",
	       Get(Vp64Opt::kServerRenderer), Get(Vp64Opt::kServerUnits), Get(Vp64Opt::kHiddenEmbarks),
	       Get(Vp64Opt::kAiSkipVisualDrain), CountWith("does not set"));
	Check("old (reproduction): an existing file that lacks the set's keys gives the table's defaults without a word",
	      Get(Vp64Opt::kServerRenderer) == 1 && Get(Vp64Opt::kServerUnits) == 1 && Get(Vp64Opt::kHiddenEmbarks) == 0 &&
	          CountWith("does not set") == 0);   // ServerUnits: the table default 1 (ticket 4781), as the set's value
}
#else
// ---------------------------------------------------------------------------------------------- ParseSet
void TestParseSet()
{
	std::vector<ProxyOptions::SetRow> rows;
	std::string why;
	bool ok = ProxyOptions::ParseSet(kSet, strlen(kSet), &rows, &why);
	Check("set: the first beta's seven rows parse", ok && rows.size() == 7, why);
	Check("set: rows carry the table's ids, spelling and values (ServerUnits = 1, AiUpdateTickMs = 0)",
	      rows.size() == 7 && rows[6].id == Vp64Opt::kServerUnits && rows[6].key == "ServerUnits" &&
	          rows[6].section == "Renderer" && rows[6].value == 1 && rows[2].id == Vp64Opt::kAiUpdateTickMs &&
	          rows[2].value == 0);
	const std::string bom = std::string("\xEF\xBB\xBF# the set\n\n  \t\nrenderer\tserverunits\t1\nPerformance\tAiUpdateTickMs\t-1");
	ok = ProxyOptions::ParseSet(bom.data(), bom.size(), &rows, &why);
	Check("set: BOM, '#' comment, blank lines, LF, no final line end, any case, -1: two rows in the table's spelling",
	      ok && rows.size() == 2 && rows[0].key == "ServerUnits" && rows[0].section == "Renderer" && rows[1].value == -1, why);
	ok = ProxyOptions::ParseSet(" Renderer \t ServerUnits \t 1 \r\n", 30, &rows, &why);
	Check("set: blanks around the fields are trimmed (as install.iss's Trim)", ok && rows.size() == 1, why);

	struct Bad
	{
		const char* text;
		const char* want;
		const char* name;
	};
	const Bad bad[] = {
	    {"Renderer\tServerRenderer\t1\r\n", "ServerRenderer is in the set", "[Renderer] ServerRenderer refused"},
	    {"Renderer\tServerUnits\t1\r\nrenderer\tSERVERUNITS\t0\r\n", "twice", "a key twice (any case) refused"},
	    {"", "empty", "an empty file refused"},
	    {"# only a comment\r\n\r\n", "empty", "only comments refused"},
	    {"Renderer\tServerUnits\r\n", "not \"Section<TAB>Key<TAB>whole number\"", "two fields refused"},
	    {"Renderer\tServerUnits\t1\tx\r\n", "not \"Section", "four fields refused"},
	    {"Renderer ServerUnits 1\r\n", "not \"Section", "spaces instead of tabs refused"},
	    {"1Renderer\tServerUnits\t1\r\n", "not \"Section", "a section name starting with a digit refused"},
	    {"Renderer\tServerUnits\t1.0\r\n", "not \"Section", "1.0 refused"},
	    {"Renderer\tServerUnits\ton\r\n", "not \"Section", "on refused"},
	    {"Renderer\tServerUnits\t\r\n", "not \"Section", "an empty value refused"},
	    {"Renderer\tServerUnits\t1234567890\r\n", "not \"Section", "ten digits refused"},
	    {"Renderer\tServerUnitz\t1\r\n", "no such option", "an unknown key refused (W31: install.iss checks syntax only)"},
	    {"Performance\tServerUnits\t1\r\n", "section is [Renderer]", "a key in another section refused"},
	    {"Renderer\tServerUnits\t2\r\n", "outside its range 0 to 1", "a value out of range refused"},
	};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		ok = ProxyOptions::ParseSet(bad[i].text, strlen(bad[i].text), &rows, &why);
		Check((std::string("set (negative): ") + bad[i].name).c_str(), !ok && Has(why, bad[i].want),
		      "ok=" + std::string(ok ? "1" : "0") + " why=" + why);
	}
	const char nul[] = "Renderer\tServerUnits\t1\0\r\n";
	ok = ProxyOptions::ParseSet(nul, sizeof(nul) - 1, &rows, &why);
	Check("set (negative): a NUL byte refused", !ok && Has(why, "NUL"), why);
	ok = ProxyOptions::ParseSet("Renderer\tServerUnits\t1\r\nbad row\r\n", 33, &rows, &why);
	Check("set (negative): the refusal names the line (line 2)", !ok && Has(why, "line 2: "), why);
}

// ---------------------------------------------------------------------------------------------- TextWithSet
void TestTextWithSet()
{
	std::vector<ProxyOptions::SetRow> rows;
	std::string why, text;
	ProxyOptions::ParseSet(kSet, strlen(kSet), &rows, &why);
	bool ok = ProxyOptions::TextWithSet(rows, true, &text, &why);
	Check("text: made with the set and ServerRenderer = 1", ok, why);
	Vp64Opt::Options o;
	struct W
	{
		static void Warn(void* ctx, const char* line) { ((std::string*)ctx)->append(line).append(" | "); }
	};
	std::string warns;
	const unsigned nw = Vp64Opt::Parse(text.data(), text.size(), o, &W::Warn, &warns);
	Check("text: parses with no warning", nw == 0, warns);
	bool all = o.value[Vp64Opt::kServerRenderer] == 1 && o.fromFile[Vp64Opt::kServerRenderer];
	for (size_t i = 0; i < rows.size(); ++i) all = all && o.value[rows[i].id] == rows[i].value && o.fromFile[rows[i].id];
	Check("text: every set key and ServerRenderer are set from the file with the set's values", all);
	int others = 0;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
	{
		bool inSet = i == Vp64Opt::kServerRenderer;
		for (size_t k = 0; k < rows.size(); ++k) inSet = inSet || rows[k].id == i;
		if (!inSet && o.fromFile[i]) ++others;
	}
	Check("text: no other option is set (they keep following the table's defaults)", others == 0);
	// only the eight commented default lines changed, each into "Key = value"
	const std::string def = DefaultText();
	std::vector<std::string> a, b;
	for (size_t p = 0, q; p < def.size(); p = q + 2)
	{
		q = def.find("\r\n", p);
		if (q == std::string::npos) q = def.size();
		a.push_back(def.substr(p, q - p));
	}
	for (size_t p = 0, q; p < text.size(); p = q + 2)
	{
		q = text.find("\r\n", p);
		if (q == std::string::npos) q = text.size();
		b.push_back(text.substr(p, q - p));
	}
	int diff = 0;
	bool shape = a.size() == b.size();
	for (size_t i = 0; shape && i < a.size(); ++i)
		if (a[i] != b[i])
		{
			++diff;
			shape = shape && a[i].compare(0, 2, "; ") == 0 && a[i].substr(2, b[i].find(" = ")) == b[i].substr(0, b[i].find(" = "));
		}
	Check("text: line for line the default file's text, only the 8 commented default lines changed (\"; Key = d\" -> "
	      "\"Key = v\"); the help line \"; ServerRenderer = 1).\" untouched",
	      shape && diff == 8 && Has(text, "\r\nServerRenderer = 1\r\n") && !Has(text, "\r\n; ServerRenderer = 0\r\n"),
	      "lines " + Str((int)a.size()) + "/" + Str((int)b.size()) + " diff " + Str(diff));
	ok = ProxyOptions::TextWithSet(rows, false, &text, &why);
	Vp64Opt::Parse(text.data(), text.size(), o, NULL, NULL);
	Check("text: serverRendererOn false leaves ServerRenderer commented (0, the default)",
	      ok && o.value[Vp64Opt::kServerRenderer] == 0 && !o.fromFile[Vp64Opt::kServerRenderer]);
}

// ---------------------------------------------------------------------------------------------- GuardWhy
void TestGuardWhy()
{
	int refusals = 0, bad = 0;
	for (int m = 0; m < 16; ++m)
	{
		const bool d33 = (m & 1) != 0, writes = (m & 2) != 0, marker = (m & 4) != 0;
		const int sr = (m & 8) ? 1 : 0;
		const std::string w = ProxyOptions::GuardWhy(d33, "D33 session: test", writes, marker, sr, true, "");
		const bool want = d33 && writes && !marker && sr == 0;
		if (!w.empty()) ++refusals;
		if (w.empty() == want) ++bad;
	}
	Check("guard rule: of the 16 combinations of D33 / writes server.cfg / shell.helper / ServerRenderer only "
	      "D33 + writes + no switch + ServerRenderer 0 refuses",
	      refusals == 1 && bad == 0);
	const std::string w = ProxyOptions::GuardWhy(true, "patch session: config mask 0x1", true, false, 0, false, "the note");
	Check("guard rule: the reason names ServerRenderer = 0, that the file does not set it, the session and the note",
	      Has(w, "ServerRenderer = 0") && Has(w, "does not set it") && Has(w, "config mask 0x1") && Has(w, "; the note") &&
	          Has(w, "a degraded world") && !Has(w, "ticket") && !Has(w, "D33"),
	      w);
	Check("guard rule: a file that sets 0 is named as such",
	      Has(ProxyOptions::GuardWhy(true, "s", true, false, 0, true, ""), "set in the file"));

	// ticket 0624 item 5: the composite guard's rule over D33 x writes x marker x ServerRenderer 0/1 x refused or not
	int crefusals = 0, cbad = 0;
	for (int m = 0; m < 32; ++m)
	{
		const bool d33 = (m & 1) != 0, writes = (m & 2) != 0, marker = (m & 4) != 0, refused = (m & 16) != 0;
		const int sr = (m & 8) ? 1 : 0;
		const std::string w = ProxyOptions::CompositeGuardWhy(d33, "D33 session: test", writes, marker, sr,
		                                                      refused ? "composite X REFUSED: missing" : "");
		const bool want = d33 && writes && !marker && sr == 1 && refused;
		if (!w.empty()) ++crefusals;
		if (w.empty() == want) ++cbad;
	}
	Check("composite guard rule: of 32 combinations (D33, writes server.cfg, shell.helper, ServerRenderer 0/1, refused) "
	      "only D33 + writes + no switch + ServerRenderer 1 + refused refuses",
	      crefusals == 1 && cbad == 0);
	const std::string cw = ProxyOptions::CompositeGuardWhy(true, "patch session: config mask 0x1", true, false, 1,
	                                                       "composite C:\\x\\shell_composite.dll REFUSED: shell_composite.dll is missing");
	Check("composite guard rule: the reason names ServerRenderer = 1, the session, the refusal and the partial install",
	      Has(cw, "ServerRenderer = 1 in a patch session") && Has(cw, "config mask 0x1") &&
	          Has(cw, "REFUSED: shell_composite.dll is missing") && Has(cw, "partial or damaged install"),
	      cw);
}

// ---------------------------------------------------------------------------------------------- OptionsBoot + guard
const char kD33Why[] = "D33 session: config mask 0xFFEC3F67, rule bits 0x0003C090, rule keys off: test";

void TestBoot()
{
	// 1. created with the set: a D33 session, the file deleted, the payload's set present
	Case c = Prepare("created-with-set", true);
	std::string path = ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	std::string g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	Check("created-with-set: the file is created; OptionsBoot returns its path", Exists(c.opt) && path == c.opt, path);
	Check("created-with-set: ServerRenderer 1 and the set's values in force (ServerUnits 1, HiddenEmbarks 1, "
	      "AiSkipVisualDrain 1, AiDrainUnordered 1, AiUpdateTickMs 0), each from the file",
	      Get(Vp64Opt::kServerRenderer) == 1 && Get(Vp64Opt::kServerUnits) == 1 && Get(Vp64Opt::kHiddenEmbarks) == 1 &&
	          Get(Vp64Opt::kAiSkipVisualDrain) == 1 && Get(Vp64Opt::kAiDrainUnordered) == 1 &&
	          Get(Vp64Opt::kAiUpdateTickMs) == 0 && FromFile(Vp64Opt::kServerRenderer) && FromFile(Vp64Opt::kServerUnits));
	Check("created-with-set: exactly one LOUD line, the re-creation, naming the set's file and its values",
	      CountWith("LOUD") == 1 && CountWith("re-created with the release's option set") == 1 &&
	          Has(LinesWith("re-created"), VP64_RELEASE_SET_FILE) && Has(LinesWith("re-created"), "ServerUnits = 1") &&
	          Has(LinesWith("re-created"), "ServerRenderer = 1"),
	      LinesWith("LOUD"));
	Check("created-with-set: the read line says 0 warnings; the guard lets the boot go on",
	      CountWith("): read, 0 warnings") == 1 && g.empty(), g);
	std::vector<ProxyOptions::SetRow> rows;
	std::string why, want;
	ProxyOptions::ParseSet(kSet, strlen(kSet), &rows, &why);
	ProxyOptions::TextWithSet(rows, true, &want, &why);
	Check("created-with-set: the file's bytes are TextWithSet's", ReadAll(c.opt) == want);
	// a second start reads the file it made: no LOUD line, no note
	ProxyRtInt::g_lines.clear();
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	Check("created-with-set: the next start reads it: no LOUD line, no note, ServerRenderer 1",
	      CountWith("LOUD") == 0 && CountWith("note:") == 0 && Get(Vp64Opt::kServerRenderer) == 1, LinesWith("options:"));
	// ticket 4931: LogValues writes one line per keyed row and none for a reserved id (empty key: "[Extras]  = 0")
	Check("created-with-set: a value line per keyed row (ServerRenderer's present) and none for a reserved id",
	      CountWith("options: [Renderer] ServerRenderer = 1 (from the file)") == 1 && CountWith("]  = ") == 0,
	      LinesWith("]  = "));

	// 2. created without the set: refusal
	c = Prepare("created-without-set", false);
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	Check("created-without-set: the file is NOT created; one LOUD line says so and names the missing set",
	      !Exists(c.opt) && CountWith("LOUD") == 1 && Has(LinesWith("LOUD"), "is NOT created") &&
	          Has(LinesWith("LOUD"), "does not exist"),
	      LinesWith("LOUD"));
	Check("created-without-set: ServerRenderer 0 (the default) and the guard refuses, naming the missing set",
	      Get(Vp64Opt::kServerRenderer) == 0 && Has(g, "ServerRenderer = 0") && Has(g, "does not exist") &&
	          Has(g, "was not created"),
	      g);
	// 2b. a set that is there but unusable
	c = Prepare("created-bad-set", true, "Renderer\tServerUnits\t5\r\n");
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	Check("created-bad-set: not created; the guard refuses and names the set's fault (outside its range)",
	      !Exists(c.opt) && Has(g, "is not usable") && Has(g, "outside its range"), g);

	// 3. a stock session: as before 0624 (the table's defaults), the set never read
	c = Prepare("stock-created", true);
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	g = ProxyRtInt::OptionsGuard(false, "stock session: test", true);
	Check("stock-created (negative): the file is created with the default text byte for byte, ServerRenderer 0, no LOUD "
	      "line, no word of the set; the guard lets it go on",
	      ReadAll(c.opt) == DefaultText() && Get(Vp64Opt::kServerRenderer) == 0 && CountWith("LOUD") == 0 &&
	          CountWith("release") == 0 && g.empty(),
	      g + " " + LinesWith("options:"));

	// 4. an existing file that lacks keys of the set (an older release's file after an update)
	c = Prepare("existing-missing-keys", true);
	const std::string older = "[Renderer]\r\nServerRenderer = 1\r\nServerUnits = 1\r\n";
	WriteAll(c.opt, older);
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	const std::string note = LinesWith("note:");
	Check("existing-missing-keys: the file is not rewritten (bytes kept)", ReadAll(c.opt) == older);
	Check("existing-missing-keys: the missing keys take the table's defaults (HiddenEmbarks 0, AiSkipVisualDrain 0, "
	      "AiDrainUnordered 0)",
	      Get(Vp64Opt::kHiddenEmbarks) == 0 && Get(Vp64Opt::kAiSkipVisualDrain) == 0 && Get(Vp64Opt::kAiDrainUnordered) == 0);
	Check("existing-missing-keys: one note line names the 3 set keys whose default differs from the release's "
	      "(HiddenEmbarks, AiSkipVisualDrain, AiDrainUnordered), not ServerArc/ServerPath/AiUpdateTickMs (default = "
	      "release's) nor ServerUnits (set); no LOUD line; the guard lets it go on",
	      CountWith("note:") == 1 && Has(note, "does not set 3 option(s)") && Has(note, "HiddenEmbarks = 0 (the release's 1)") &&
	          !Has(note, "AiUpdateTickMs") && Has(note, "AiSkipVisualDrain = 0 (the release's 1)") &&
	          Has(note, "AiDrainUnordered") && !Has(note, "ServerArc") && !Has(note, "ServerPath") &&
	          !Has(note, "ServerUnits") && CountWith("LOUD") == 0 && g.empty(),
	      note + " / " + g);

	// 5. a hand-edited file: ServerRenderer = 0 set in a D33 session
	c = Prepare("hand-edited-0", true);
	const std::string hand = "[Renderer]\r\nServerRenderer = 0\r\n";
	WriteAll(c.opt, hand);
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	Check("hand-edited-0: the guard refuses (\"set in the file\", the session named); the file is kept as it is",
	      Has(g, "set in the file") && Has(g, "rule keys off: test") && ReadAll(c.opt) == hand, g);

	// 6. an existing file that does not set ServerRenderer at all (the proxy's own default text) in a D33 session
	c = Prepare("existing-default-text", true);
	WriteAll(c.opt, DefaultText());
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	Check("existing-default-text: the guard refuses (\"the table's default\")", Has(g, "the table's default"), g);

	// 7. the test hooks: one LOUD line each, never silent
	c = Prepare("hook-server-config", true);
	WriteAll(c.opt, hand);
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	ProxyRtInt::g_lines.clear();
	g = ProxyRtInt::OptionsGuard(true, kD33Why, false);
	Check("hook server_config=: skipped, with ONE LOUD line naming the hook",
	      g.empty() && CountWith("LOUD") == 1 && Has(LinesWith("LOUD"), "TEST HOOK") && Has(LinesWith("LOUD"), "server_config="),
	      LinesWith("options:"));
	c = Prepare("hook-shell-helper", true);
	WriteAll(c.opt, hand);
	CreateDirectoryA((c.dir + "\\crashlogs").c_str(), NULL);
	WriteAll(c.dir + "\\crashlogs\\shell.helper", "");
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	ProxyRtInt::g_lines.clear();
	g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	Check("hook crashlogs\\shell.helper: skipped, with ONE LOUD line naming the hook",
	      g.empty() && CountWith("LOUD") == 1 && Has(LinesWith("LOUD"), "crashlogs\\shell.helper"), LinesWith("options:"));
	DeleteFileA((c.dir + "\\crashlogs\\shell.helper").c_str());
	ProxyRtInt::g_lines.clear();
	g = ProxyRtInt::OptionsGuard(true, kD33Why, true);
	Check("hook crashlogs\\shell.helper (negative): the switch removed, the same session is refused", !g.empty(), g);

	// 7b. ticket 0624 item 5: the composite guard through ProxyRtInt::CompositeGuard (ServerRenderer = 1 in force)
	const char kRefused[] = "composite C:\\p\\shell_composite.dll REFUSED: shell_composite.dll is missing";
	c = Prepare("composite-guard", true);
	WriteAll(c.opt, "[Renderer]\r\nServerRenderer = 1\r\n");
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	ProxyRtInt::g_lines.clear();
	g = ProxyRtInt::CompositeGuard(true, kD33Why, true, kRefused);
	Check("composite guard: D33, ServerRenderer 1, refused: refuses with the refusal in the reason, no line of its own",
	      Has(g, "REFUSED: shell_composite.dll is missing") && ProxyRtInt::g_lines.empty(), g);
	g = ProxyRtInt::CompositeGuard(true, kD33Why, true, "");
	Check("composite guard (negative): an accepted composite (\"\") goes on, no line", g.empty() && ProxyRtInt::g_lines.empty(), g);
	g = ProxyRtInt::CompositeGuard(true, kD33Why, true, NULL);
	Check("composite guard (negative): NULL as not refused", g.empty() && ProxyRtInt::g_lines.empty(), g);
	g = ProxyRtInt::CompositeGuard(false, "stock session: test", true, kRefused);
	Check("composite guard (negative): a refused composite in a stock session goes on as before 0624, no line",
	      g.empty() && ProxyRtInt::g_lines.empty(), g);
	g = ProxyRtInt::CompositeGuard(true, kD33Why, false, kRefused);
	Check("composite guard hook server_config=: skipped, with ONE LOUD TEST HOOK line naming the refusal",
	      g.empty() && CountWith("LOUD") == 1 && Has(LinesWith("LOUD"), "TEST HOOK: the composite guard was skipped") &&
	          Has(LinesWith("LOUD"), "server_config=") && Has(LinesWith("LOUD"), "is missing"),
	      LinesWith("options:"));
	ProxyRtInt::g_lines.clear();
	CreateDirectoryA((c.dir + "\\crashlogs").c_str(), NULL);
	WriteAll(c.dir + "\\crashlogs\\shell.helper", "");
	g = ProxyRtInt::CompositeGuard(true, kD33Why, true, kRefused);
	Check("composite guard hook crashlogs\\shell.helper: skipped, with ONE LOUD TEST HOOK line",
	      g.empty() && CountWith("LOUD") == 1 && Has(LinesWith("LOUD"), "crashlogs\\shell.helper"), LinesWith("options:"));
	DeleteFileA((c.dir + "\\crashlogs\\shell.helper").c_str());
	WriteAll(c.opt, "[Renderer]\r\nServerRenderer = 0\r\n");
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	ProxyRtInt::g_lines.clear();
	g = ProxyRtInt::CompositeGuard(true, kD33Why, true, kRefused);
	Check("composite guard (negative): with ServerRenderer = 0 it is not its case (the renderer guard's), no line",
	      g.empty() && ProxyRtInt::g_lines.empty(), g);

	// 8. a stock session with ServerRenderer = 0 (the thin client, increment 1): nothing
	c = Prepare("stock-0", true);
	WriteAll(c.opt, hand);
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	ProxyRtInt::g_lines.clear();
	g = ProxyRtInt::OptionsGuard(false, "stock session: test", true);
	Check("stock-0 (negative): a stock session with ServerRenderer = 0 goes on, no line", g.empty() && ProxyRtInt::g_lines.empty(), g);

	// 9. a race: the file appears between the check and the write (CREATE_NEW): kept, read
	c = Prepare("create-exists", true);
	WriteAll(c.opt, "x");
	unsigned long err = 0;
	Check("CreateWithText: an existing file is never replaced (1, bytes kept)",
	      ProxyOptions::CreateWithText(W(c.opt).c_str(), "new", &err) == 1 && ReadAll(c.opt) == "x");
	Check("CreateWithText: a missing folder fails (2, an error code)",
	      ProxyOptions::CreateWithText(W(c.dir + "\\no-such-folder\\VP64Options.ini").c_str(), "new", &err) == 2 && err != 0);
	// 10. a set file over 64 KB is refused, a folder in its place cannot be read
	c = Prepare("set-too-large", true, "");
	WriteAll(c.x64 + "\\" VP64_RELEASE_SET_FILE, std::string(70000, '#'));
	std::string sp;
	Check("ReadSet: a set over 64 KB: -1, \"larger than 64 KB\"",
	      ProxyOptions::ReadSet(c.x64, &rows, &sp, &why) == -1 && Has(why, "64 KB"), why);
	Check("ReadSet: no file: 0, \"no such file\"", ProxyOptions::ReadSet(c.dir + "\\none", &rows, &sp, &why) == 0, why);
}

// ---------------------------------------------------------------------------------------------- ticket 5668 (live)
// The message of post k, decoded onto the defaults; its revision into *rev.
bool PostValues(size_t k, Vp64Opt::Options* o, unsigned* rev)
{
	Vp64Opt::Options base;
	base.SetDefaults();
	char why[200];
	if (k >= ProxyRtInt::g_posts.size()) return false;
	const std::string& m = ProxyRtInt::g_posts[k];
	return Vp64Opt::DecodeLive((const unsigned char*)m.data(), m.size(), base, o, rev, NULL, NULL, NULL, why, sizeof(why));
}

unsigned LiveRev()
{
	Vp64Opt::Options o;
	unsigned r = 0;
	ProxyRtInt::LiveOptionsValues(&o, &r);
	return r;
}

int LiveGet(Vp64Opt::Id id)
{
	Vp64Opt::Options o;
	unsigned r = 0;
	ProxyRtInt::LiveOptionsValues(&o, &r);
	return o.value[id];
}

// Replaces the first "from" in the file by "to".
void Swap(const std::string& path, const char* from, const char* to)
{
	std::string t = ReadAll(path);
	const size_t at = t.find(from);
	if (at != std::string::npos) t.replace(at, strlen(from), to);
	WriteAll(path, t);
}

void TestLive()
{
	Case c = Prepare("live", true);
	ProxyRtInt::g_posts.clear();
	ProxyRtInt::OptionsBoot(c.x64, true, kD33Why);
	const int bootSmooth = Get(Vp64Opt::kFixSmoothWheel);
	Check("live: the boot starts the watch: revision 0 = the boot's values, one line",
	      CountWith("live: revision 0 = the values above") == 1 && LiveRev() == 0, LinesWith("live:"));
	Check("live: nothing is posted before the first poll", ProxyRtInt::g_posts.empty());
	// the first poll: the file as at the boot (no change), revision 0 posted with every value
	unsigned long t = 100000;
	ProxyRtInt::g_lines.clear();
	ProxyRtInt::LiveOptionsPollAt(t);
	Vp64Opt::Options o;
	unsigned rev = 99;
	Check("live: the first poll posts revision 0 once, and it decodes to the boot's values",
	      ProxyRtInt::g_posts.size() == 1 && PostValues(0, &o, &rev) && rev == 0 &&
	          memcmp(o.value, ProxyRtInt::ProxyOptions().value, sizeof(o.value)) == 0 &&
	          strcmp(o.WindowTitlePrefix(), ProxyRtInt::ProxyOptions().WindowTitlePrefix()) == 0,
	      LinesWith("options:"));
	Check("live: the first poll reads nothing (the file is as at the boot)", CountWith("live read") == 0 &&
	      CountWith("no value in force changed") == 0, LinesWith("live"));
	// a hand edit within the second: not looked at yet
	Swap(c.opt, "; FixSmoothWheel = 1", "FixSmoothWheel = 0");
	ProxyRtInt::LiveOptionsPollAt(t + 500);
	Check("live: within a second of the last look the file is not looked at", LiveRev() == 0 && ProxyRtInt::g_posts.size() == 1);
	// two looks a second apart (ticket 5912): revision 1, posted, the log names it and the group; the boot's values stay
	ProxyRtInt::g_lines.clear();
	ProxyRtInt::LiveOptionsPollAt(t + 1000);
	Check("live: the first look at a hand edit takes nothing yet", LiveRev() == 0 && ProxyRtInt::g_posts.size() == 1);
	ProxyRtInt::LiveOptionsPollAt(t += 2000);
	Check("live: a hand edit of a group A option makes revision 1, posted with the new value",
	      LiveRev() == 1 && LiveGet(Vp64Opt::kFixSmoothWheel) == 0 && ProxyRtInt::g_posts.size() == 2 && PostValues(1, &o, &rev) &&
	          rev == 1 && o.value[Vp64Opt::kFixSmoothWheel] == 0 && o.fromFile[Vp64Opt::kFixSmoothWheel] == 1,
	      LinesWith("live"));
	Check("live: its log lines name the revision, the change and its group",
	      CountWith("live: revision 1: 1 change(s)") == 1 && CountWith("[Extras] FixSmoothWheel 1 -> 0 (A)") == 1 &&
	          CountWith("revision 1: [Extras] FixSmoothWheel = 0 takes effect at once") == 1 &&
	          CountWith("revision 1 sent to the server") == 1,
	      LinesWith("live"));
	Check("live: ProxyOptions() keeps the boot's values (nothing acts on a live value before 5670)",
	      Get(Vp64Opt::kFixSmoothWheel) == bootSmooth);
	// the file changed but no value: no revision, no post
	ProxyRtInt::g_lines.clear();
	WriteAll(c.opt, ReadAll(c.opt) + "; a note added by hand\r\n");
	ProxyRtInt::LiveOptionsPollAt(t + 2000);
	Check("live: a change of comments only: no new revision, nothing posted, one line saying so",
	      LiveRev() == 1 && ProxyRtInt::g_posts.size() == 2 && CountWith("no value in force changed (revision 1 stays)") == 1,
	      LinesWith("live"));
	// an unusable value: the value in force is kept, LOUD, no revision
	ProxyRtInt::g_lines.clear();
	Swap(c.opt, "FixSmoothWheel = 0", "FixSmoothWheel = sometimes");
	ProxyRtInt::LiveOptionsPollAt(t + 3000);
	ProxyRtInt::LiveOptionsPollAt(t += 4000);
	Check("live: an unusable value keeps the value in force (0, not the default 1), LOUD, no revision, nothing posted",
	      LiveRev() == 1 && LiveGet(Vp64Opt::kFixSmoothWheel) == 0 && ProxyRtInt::g_posts.size() == 2 &&
	          CountWith("LOUD: live: [Extras] FixSmoothWheel: the file's value cannot be used: the value in force 0 is kept") == 1 &&
	          CountWith("live read of") == 1,
	      LinesWith("live"));
	// a broken file (UTF-16 big-endian, which cannot be read): kept, one LOUD line, tried again; then repaired
	const std::string good = ReadAll(c.opt);
	ProxyRtInt::g_lines.clear();
	WriteAll(c.opt, std::string("\xFE\xFF\0[", 4));
	ProxyRtInt::LiveOptionsPollAt(t + 4000);
	ProxyRtInt::LiveOptionsPollAt(t + 5000);
	Check("live: an unreadable file keeps every value in force (revision 1), one LOUD line for two looks",
	      LiveRev() == 1 && LiveGet(Vp64Opt::kFixSmoothWheel) == 0 && LiveGet(Vp64Opt::kServerRenderer) == 1 &&
	          CountWith("LOUD: live:") == 1 && CountWith("cannot be read") == 1 && ProxyRtInt::g_posts.size() == 2,
	      LinesWith("live"));
	// deleted: kept, one LOUD line; back: read
	ProxyRtInt::g_lines.clear();
	DeleteFileA(c.opt.c_str());
	ProxyRtInt::LiveOptionsPollAt(t + 6000);
	ProxyRtInt::LiveOptionsPollAt(t + 7000);
	Check("live: a deleted file keeps every value in force, one LOUD line", LiveRev() == 1 && CountWith("cannot be found") == 1,
	      LinesWith("live"));
	WriteAll(c.opt, good);
	Swap(c.opt, "FixSmoothWheel = sometimes", "FixSmoothWheel = 1");
	ProxyRtInt::LiveOptionsPollAt(t + 8000);
	ProxyRtInt::LiveOptionsPollAt(t += 9000);
	Check("live: the file back with FixSmoothWheel = 1: revision 2, posted",
	      LiveRev() == 2 && LiveGet(Vp64Opt::kFixSmoothWheel) == 1 && ProxyRtInt::g_posts.size() == 3 && PostValues(2, &o, &rev) &&
	          rev == 2 && o.value[Vp64Opt::kFixSmoothWheel] == 1,
	      LinesWith("live"));
	// the menu's way: LiveOptionsSet writes one line; the next poll reads at once (no wait for the second)
	std::string why;
	const std::string before = ReadAll(c.opt);
	ProxyRtInt::g_lines.clear();
	Check("live: LiveOptionsSet MaxFrameRate = 30: written", ProxyRtInt::LiveOptionsSet("MaxFrameRate", "30", &why), why);
	ProxyRtInt::LiveOptionsPollAt(t + 8001);
	Check("live: the poll after it reads at once: revision 3 with MaxFrameRate 30, posted",
	      LiveRev() == 3 && LiveGet(Vp64Opt::kMaxFrameRate) == 30 && ProxyRtInt::g_posts.size() == 4 && PostValues(3, &o, &rev) &&
	          rev == 3 && o.value[Vp64Opt::kMaxFrameRate] == 30,
	      LinesWith("live"));
	const std::string after = ReadAll(c.opt);
	Check("live: the write changed one line of the file (the commented MaxFrameRate line)",
	      after.size() == before.size() - 1 && Has(after, "\r\nMaxFrameRate = 30\r\n") && !Has(after, "; MaxFrameRate = 0\r\n"));
	// refusals: an unusable value, an unknown option, a read-only file: false, why, the file and the revision unchanged
	Check("live: LiveOptionsSet MaxFrameRate = fast: refused (unusable value), nothing written",
	      !ProxyRtInt::LiveOptionsSet("MaxFrameRate", "fast", &why) && Has(why, "unusable value") && ReadAll(c.opt) == after, why);
	Check("live: LiveOptionsSet of an unknown option: refused", !ProxyRtInt::LiveOptionsSet("NoSuchKey", "1", &why) &&
	      Has(why, "unknown option"), why);
	SetFileAttributesA(c.opt.c_str(), FILE_ATTRIBUTE_READONLY);
	ProxyRtInt::g_lines.clear();
	Check("live: LiveOptionsSet into a read-only file: refused, LOUD, the file unchanged",
	      !ProxyRtInt::LiveOptionsSet("MaxFrameRate", "45", &why) && Has(why, "read-only") && ReadAll(c.opt) == after &&
	          CountWith("LOUD: live: MaxFrameRate = 45 NOT written") == 1,
	      why);
	SetFileAttributesA(c.opt.c_str(), FILE_ATTRIBUTE_NORMAL);
	ProxyRtInt::LiveOptionsPollAt(t + 9000);
	Check("live: after the refusals: still revision 3 with MaxFrameRate 30", LiveRev() == 3 && LiveGet(Vp64Opt::kMaxFrameRate) == 30);
	// a post that fails is sent again at the next poll (the revision is not lost)
	ProxyRtInt::g_postRefuse = 1;
	ProxyRtInt::g_lines.clear();
	Check("live: LiveOptionsSet KeepRuns = 7 (group E)", ProxyRtInt::LiveOptionsSet("KeepRuns", "7", &why), why);
	ProxyRtInt::LiveOptionsPollAt(t + 9001);
	const size_t postsAfterFail = ProxyRtInt::g_posts.size();
	ProxyRtInt::LiveOptionsPollAt(t + 9002);
	Check("live: a refused post of revision 4 is sent at the next poll, once",
	      LiveRev() == 4 && postsAfterFail == 4 && ProxyRtInt::g_posts.size() == 5 && PostValues(4, &o, &rev) && rev == 4 &&
	          o.value[Vp64Opt::kKeepRuns] == 7 && CountWith("revision 4 could not be sent") == 1,
	      LinesWith("live"));
	Check("live: a group E change says when it takes effect",
	      CountWith("revision 4: [Logs] KeepRuns = 7 takes effect from the next start of the game (group E") == 1,
	      LinesWith("revision 4"));
	ProxyRtInt::LiveOptionsPollAt(t + 10002);
	Check("live: the revision count: 4 changes of a value, 4 revisions; 5 posts (revision 0 to 4), none twice",
	      LiveRev() == 4 && ProxyRtInt::g_posts.size() == 5);
	// a boot without a file path watches nothing: the poll does nothing, a set is refused
	SetEnvironmentVariableA("VP64_OPTIONS", std::string(1100, 'x').c_str());
	ProxyRtInt::g_posts.clear();
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	ProxyRtInt::LiveOptionsPollAt(t + 20000);
	Check("live: no path at the boot: no watch, nothing posted, a set refused",
	      ProxyRtInt::g_posts.empty() && !ProxyRtInt::LiveOptionsSet("MaxFrameRate", "5", &why) && Has(why, "no options file"),
	      why);
	SetEnvironmentVariableA("VP64_OPTIONS", c.opt.c_str());
}

// ---------------------------------------------------------------------------------------------- ticket 5670 (apply)
unsigned long g_applyClock = 500000;

// key = value through the menu's writer, then the poll that reads it (the apply runs inside it). False: not written.
bool SetPoll(const char* key, const char* value)
{
	std::string why;
	const bool ok = ProxyRtInt::LiveOptionsSet(key, value, &why);
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	return ok;
}

// The calls recorded since `from` for sink id: their count; the last one's value in *value.
int CallsOf(size_t from, int id, int* value = NULL, SinkCall* last = NULL)
{
	int n = 0;
	for (size_t i = from; i < g_sinkCalls.size(); ++i)
		if (g_sinkCalls[i].id == id)
		{
			++n;
			if (value) *value = g_sinkCalls[i].value;
			if (last) *last = g_sinkCalls[i];
		}
	return n;
}

std::string CallsText(size_t from)
{
	std::string s;
	for (size_t i = from; i < g_sinkCalls.size(); ++i)
	{
		const SinkCall& k = g_sinkCalls[i];
		s += (k.id < 0 ? std::string("title") : std::string(Vp64Opt::Definition((Vp64Opt::Id)k.id).key)) + "=" +
		     (k.id < 0 ? k.text : Str(k.value)) + " ";
	}
	return s;
}

struct OneOption
{
	Vp64Opt::Id id;
	const char* on;    // a value other than the boot's (set first)
	int onValue;       // its effective value
};

void TestApply()
{
	Case c = Prepare("apply", false);
	for (int i = 0; i <= Vp64Opt::kCount; ++i) g_sinkResult[i] = ProxyLive::kApplied;
	g_net = 0;
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);   // revision 0 posted
	g_sinkCalls.clear();
	// The boot's values of a stock file (every default): the switches EnableBugfixes 1, EnableVisualAdditions 0
	Check("apply: the boot's file gives the defaults (EnableBugfixes 1, EnableVisualAdditions 0)",
	      Get(Vp64Opt::kEnableBugfixes) == 1 && Get(Vp64Opt::kEnableVisualAdditions) == 0);
	Check("apply: before any revision the step knows no value (a new boot forgets)",
	      ProxyLive::Test::InForce(Vp64Opt::kFixSmoothWheel) == -999);
	// Every option both ways: the change reaches its sink with the value, one "applied" line; back the same
	const OneOption kAll[] = {
	    {Vp64Opt::kAiUpdateTickMs, "-1", -1},       {Vp64Opt::kAiSkipVisualDrain, "2", 2},
	    {Vp64Opt::kAiDrainUnordered, "1", 1},       {Vp64Opt::kPlotYieldsOneCrossing, "1", 1},
	    {Vp64Opt::kMaxFrameRate, "48", 48},         {Vp64Opt::kModelCaptureStaging, "0", 0},
	    {Vp64Opt::kFixSmoothWheel, "0", 0},         {Vp64Opt::kFixMinimapUnexplored, "0", 0},
	    {Vp64Opt::kServerMinimap, "1", 1},          // ticket 5729
	    {Vp64Opt::kServerPath, "1", 1},             // ticket 5729
	    {Vp64Opt::kServerArc, "1", 1},              // ticket 5729
	    {Vp64Opt::kServerUnits, "0", 0},            // ticket 5730 (the default is 1)
	    {Vp64Opt::kServerCombat, "0", 0},           // ticket 5731 (the default is 1)
	    {Vp64Opt::kFixMusicKeptSound, "0", 0},      // ticket 5924 (the default is 1)
	    {Vp64Opt::kEndTurnQuickTick, "1", 1}};      // ticket 5645
	for (size_t k = 0; k < sizeof(kAll) / sizeof(kAll[0]); ++k)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition(kAll[k].id);
		const int boot = ProxyLive::EffectiveValue(ProxyRtInt::ProxyOptions(), kAll[k].id);
		const std::string bootText = Str(ProxyRtInt::ProxyOptions().value[kAll[k].id]);
		if (!Check((std::string("apply: ") + d.key + ": the test's value differs from the boot's").c_str(), boot != kAll[k].onValue))
			continue;
		size_t from = g_sinkCalls.size();
		ProxyRtInt::g_lines.clear();
		SetPoll(d.key, kAll[k].on);
		int v = -999;
		const std::string applied = std::string("live: [") + d.section + "] " + d.key + " = " + Str(kAll[k].onValue) + " applied:";
		Check((std::string("apply: ") + d.key + " = " + kAll[k].on + ": its sink alone, once, with the value; one applied line").c_str(),
		      CallsOf(from, kAll[k].id, &v) == 1 && v == kAll[k].onValue && g_sinkCalls.size() == from + 1 &&
		          CountWith(applied.c_str()) == 1 && ProxyLive::Test::InForce(kAll[k].id) == kAll[k].onValue,
		      CallsText(from) + " / " + LinesWith("5670"));
		from = g_sinkCalls.size();
		SetPoll(d.key, bootText.c_str());
		Check((std::string("apply: ") + d.key + " back to " + bootText + ": its sink again with the boot's value").c_str(),
		      CallsOf(from, kAll[k].id, &v) == 1 && v == boot && g_sinkCalls.size() == from + 1 &&
		          ProxyLive::Test::InForce(kAll[k].id) == boot,
		      CallsText(from));
	}
	// The pacing sinks are handed the companion values in force
	size_t from = g_sinkCalls.size();
	SetPoll("AiDrainUnordered", "1");
	SetPoll("AiSkipVisualDrain", "2");
	SinkCall last;
	Check("apply: AiSkipVisualDrain's sink sees AiDrainUnordered in force (1), set one revision before",
	      CallsOf(from, Vp64Opt::kAiSkipVisualDrain, NULL, &last) == 1 && last.value == 2 && last.drain == 1 && last.skip == 2,
	      CallsText(from));
	SetPoll("AiDrainUnordered", "0");
	SetPoll("AiSkipVisualDrain", "0");
	// An extra by its effective value: WarSongsOnly = 1 under EnableVisualAdditions = 0 changes nothing that acts
	from = g_sinkCalls.size();
	const long appliesBefore = ProxyLive::Test::Applies();
	SetPoll("WarSongsOnly", "1");
	SetPoll("ExperimentBriefMovement", "1");
	Check("apply: WarSongsOnly = 1 and ExperimentBriefMovement = 1 under EnableVisualAdditions = 0: no sink called, no apply",
	      g_sinkCalls.size() == from && ProxyLive::Test::Applies() == appliesBefore, CallsText(from));
	// ... and the switch on: both members' sinks with 1, the line says why it is in effect only now
	ProxyRtInt::g_lines.clear();
	SetPoll("EnableVisualAdditions", "1");
	int vw = -1, vb = -1;
	Check("apply: EnableVisualAdditions = 1: the sinks of WarSongsOnly and ExperimentBriefMovement with 1 (a switch change is "
	      "a change of each member)",
	      CallsOf(from, Vp64Opt::kWarSongsOnly, &vw) == 1 && vw == 1 && CallsOf(from, Vp64Opt::kExperimentBriefMovement, &vb) == 1 &&
	          vb == 1 && g_sinkCalls.size() == from + 2,
	      CallsText(from));
	ProxyRtInt::g_lines.clear();
	from = g_sinkCalls.size();
	SetPoll("EnableVisualAdditions", "0");
	Check("apply: EnableVisualAdditions = 0: both with 0, the lines name the switch",
	      CallsOf(from, Vp64Opt::kWarSongsOnly, &vw) == 1 && vw == 0 && CallsOf(from, Vp64Opt::kExperimentBriefMovement, &vb) == 1 &&
	          vb == 0 && CountWith("(in effect 0: WarSongsOnly: off: EnableVisualAdditions = 0") == 1,
	      LinesWith("5670"));
	// Ticket 5924: LeaderWarThemeAtWar, by its own line under EnableVisualAdditions = 1, and off with the switch
	SetPoll("WarSongsOnly", "0");
	SetPoll("ExperimentBriefMovement", "0");
	SetPoll("EnableVisualAdditions", "1");
	from = g_sinkCalls.size();
	ProxyRtInt::g_lines.clear();
	SetPoll("LeaderWarThemeAtWar", "1");
	int vl = -1;
	Check("apply: LeaderWarThemeAtWar = 1 under EnableVisualAdditions = 1: its sink alone, once, with 1; one applied line; the "
	      "change is told as at once (A)",
	      CallsOf(from, Vp64Opt::kLeaderWarThemeAtWar, &vl) == 1 && vl == 1 && g_sinkCalls.size() == from + 1 &&
	          CountWith("live: [Extras] LeaderWarThemeAtWar = 1 applied:") == 1 &&
	          CountWith("[Extras] LeaderWarThemeAtWar 0 -> 1 (A)") == 1,
	      CallsText(from) + " / " + LinesWith("live"));
	from = g_sinkCalls.size();
	SetPoll("EnableVisualAdditions", "0");
	Check("apply: EnableVisualAdditions = 0: LeaderWarThemeAtWar's sink with 0",
	      CallsOf(from, Vp64Opt::kLeaderWarThemeAtWar, &vl) == 1 && vl == 0 && g_sinkCalls.size() == from + 1, CallsText(from));
	SetPoll("LeaderWarThemeAtWar", "0");
	SetPoll("WarSongsOnly", "1");
	SetPoll("ExperimentBriefMovement", "1");
	// EnableBugfixes = 0: FixSmoothWheel, FixMinimapUnexplored and FixMusicKeptSound (all 1) get 0; back: 1
	from = g_sinkCalls.size();
	SetPoll("EnableBugfixes", "0");
	int vs = -1, vm = -1, vk = -1;
	Check("apply: EnableBugfixes = 0: the sinks of FixSmoothWheel, FixMinimapUnexplored and FixMusicKeptSound with 0",
	      CallsOf(from, Vp64Opt::kFixSmoothWheel, &vs) == 1 && vs == 0 && CallsOf(from, Vp64Opt::kFixMinimapUnexplored, &vm) == 1 &&
	          vm == 0 && CallsOf(from, Vp64Opt::kFixMusicKeptSound, &vk) == 1 && vk == 0 && g_sinkCalls.size() == from + 3,
	      CallsText(from));
	from = g_sinkCalls.size();
	SetPoll("EnableBugfixes", "1");
	Check("apply: EnableBugfixes = 1: the three with 1 again",
	      CallsOf(from, Vp64Opt::kFixSmoothWheel, &vs) == 1 && vs == 1 && CallsOf(from, Vp64Opt::kFixMinimapUnexplored, &vm) == 1 &&
	          vm == 1 && CallsOf(from, Vp64Opt::kFixMusicKeptSound, &vk) == 1 && vk == 1, CallsText(from));
	SetPoll("WarSongsOnly", "0");
	SetPoll("ExperimentBriefMovement", "0");
	// A handed result: its own line
	g_sinkResult[Vp64Opt::kMaxFrameRate] = ProxyLive::kHanded;
	ProxyRtInt::g_lines.clear();
	SetPoll("MaxFrameRate", "60");
	Check("apply: a sink that hands over: one \"handed over\" line, the value in force", CountWith("MaxFrameRate = 60 handed over:") == 1 &&
	      ProxyLive::Test::InForce(Vp64Opt::kMaxFrameRate) == 60, LinesWith("5670"));
	g_sinkResult[Vp64Opt::kMaxFrameRate] = ProxyLive::kApplied;
	SetPoll("MaxFrameRate", "0");
	// Options outside the proxy's set: no apply at all
	from = g_sinkCalls.size();
	const long applies = ProxyLive::Test::Applies();
	const long askedBefore = g_netAsked;
	SetPoll("KeepRuns", "9");
	SetPoll("RoadJitter", "3");
	Check("apply: changes of other parts' options (KeepRuns, RoadJitter): no apply, no sink, no question",
	      ProxyLive::Test::Applies() == applies && g_sinkCalls.size() == from && g_netAsked == askedBefore, CallsText(from));
	// The title: handed to its sink with the text
	from = g_sinkCalls.size();
	ProxyRtInt::g_lines.clear();
	SetPoll("WindowTitlePrefix", "x y ");
	SinkCall tl;
	Check("apply: WindowTitlePrefix = \"x y \": its sink with the text, one applied line",
	      CallsOf(from, -1, NULL, &tl) == 1 && tl.text == "x y " && CountWith("WindowTitlePrefix = \"x y \" applied:") == 1 &&
	          strcmp(ProxyLive::Test::TitleInForce(), "x y ") == 0,
	      LinesWith("5670"));

	// ---- negative: a refusal keeps the value the feature runs with, LOUD, and is not tried again for the same value
	g_sinkResult[Vp64Opt::kFixSmoothWheel] = ProxyLive::kRefused;
	from = g_sinkCalls.size();
	ProxyRtInt::g_lines.clear();
	SetPoll("FixSmoothWheel", "0");
	Check("apply (negative): a refused FixSmoothWheel = 0: one LOUD NOT applied line, the feature keeps 1",
	      CallsOf(from, Vp64Opt::kFixSmoothWheel) == 1 &&
	          CountWith("LOUD: live: [Extras] FixSmoothWheel = 0 NOT applied: the test's sink took 0; the feature keeps 1") == 1 &&
	          ProxyLive::Test::InForce(Vp64Opt::kFixSmoothWheel) == 1 && ProxyLive::Test::Refused() >= 1,
	      LinesWith("5670"));
	SetPoll("MaxFrameRate", "30");
	Check("apply (negative): the next revision (another option) does not try the refused value again",
	      CallsOf(from, Vp64Opt::kFixSmoothWheel) == 1, CallsText(from));
	g_sinkResult[Vp64Opt::kFixSmoothWheel] = ProxyLive::kApplied;
	SetPoll("FixSmoothWheel", "1");
	Check("apply (negative): the file back to the value in force: nothing to do", CallsOf(from, Vp64Opt::kFixSmoothWheel) == 1,
	      CallsText(from));
	SetPoll("FixSmoothWheel", "0");
	Check("apply: then 0 again: tried again (applied now)", CallsOf(from, Vp64Opt::kFixSmoothWheel) == 2 &&
	      ProxyLive::Test::InForce(Vp64Opt::kFixSmoothWheel) == 0, CallsText(from));
	SetPoll("FixSmoothWheel", "1");
	SetPoll("MaxFrameRate", "0");
	g_sinkResult[Vp64Opt::kCount] = ProxyLive::kRefused;
	ProxyRtInt::g_lines.clear();
	SetPoll("WindowTitlePrefix", "z");
	Check("apply (negative): a refused title: LOUD, the title keeps the old prefix",
	      CountWith("LOUD: live: [Shell] WindowTitlePrefix = \"z\" NOT applied") == 1 &&
	          strcmp(ProxyLive::Test::TitleInForce(), "x y ") == 0,
	      LinesWith("5670"));
	g_sinkResult[Vp64Opt::kCount] = ProxyLive::kApplied;

	// ---- the network game hold (5.1): not picture-only options are held, picture-only ones applied in the same revision
	g_net = 1;
	from = g_sinkCalls.size();
	const long asked = g_netAsked;
	ProxyRtInt::g_lines.clear();
	{
		std::string why;
		ProxyRtInt::LiveOptionsSet("AiUpdateTickMs", "20", &why);
		ProxyRtInt::LiveOptionsSet("MaxFrameRate", "75", &why);
		ProxyRtInt::LiveOptionsSet("PlotYieldsOneCrossing", "1", &why);
		ProxyRtInt::LiveOptionsSet("ExperimentBriefMovement", "1", &why);
		ProxyRtInt::LiveOptionsSet("EnableVisualAdditions", "1", &why);
		ProxyRtInt::LiveOptionsSet("ServerUnits", "0", &why);
		ProxyRtInt::LiveOptionsSet("ServerCombat", "0", &why);
		ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	}
	Check("apply (network game): ServerCombat = 0 held with one LOUD line, its sink not called (ticket 5731)",
	      CallsOf(from, Vp64Opt::kServerCombat) == 0 && CountWith("LOUD: live: [Renderer] ServerCombat = 0 held") == 1 &&
	          ProxyLive::Test::InForce(Vp64Opt::kServerCombat) == 1,
	      CallsText(from) + " / " + LinesWith("5670"));
	Check("apply (network game): ServerUnits = 0 held with one LOUD line, its sink not called (ticket 5730)",
	      CallsOf(from, Vp64Opt::kServerUnits) == 0 && CountWith("LOUD: live: [Renderer] ServerUnits = 0 held") == 1 &&
	          ProxyLive::Test::InForce(Vp64Opt::kServerUnits) == 1,
	      CallsText(from) + " / " + LinesWith("5670"));
	Check("apply (network game): AiUpdateTickMs (unknown), PlotYieldsOneCrossing (must match) and ExperimentBriefMovement "
	      "(unknown) held with one LOUD line each; MaxFrameRate (picture only) applied; the question asked once",
	      CallsOf(from, Vp64Opt::kAiUpdateTickMs) == 0 && CallsOf(from, Vp64Opt::kPlotYieldsOneCrossing) == 0 &&
	          CallsOf(from, Vp64Opt::kExperimentBriefMovement) == 0 && CallsOf(from, Vp64Opt::kMaxFrameRate) == 1 &&
	          CountWith("LOUD: live: [Performance] AiUpdateTickMs = 20 held: a network or hot seat game runs (network game: "
	                    "unknown") == 1 &&
	          CountWith("LOUD: live: [Performance] PlotYieldsOneCrossing = 1 held") == 1 &&
	          CountWith("LOUD: live: [Extras] ExperimentBriefMovement = 1 held") == 1 && g_netAsked == asked + 1 &&
	          ProxyLive::Test::InForce(Vp64Opt::kAiUpdateTickMs) == 0 && ProxyLive::Test::InForce(Vp64Opt::kMaxFrameRate) == 75,
	      CallsText(from) + " / " + LinesWith("5670"));
	ProxyRtInt::g_lines.clear();
	SetPoll("MaxFrameRate", "80");
	Check("apply (network game): a later revision does not repeat the held lines",
	      CountWith("held:") == 0 && CallsOf(from, Vp64Opt::kAiUpdateTickMs) == 0, LinesWith("5670"));
	g_net = -1;
	ProxyRtInt::g_lines.clear();
	SetPoll("AiUpdateTickMs", "30");
	Check("apply (negative): the game type unanswered counts as a network game: held, the line says so",
	      CallsOf(from, Vp64Opt::kAiUpdateTickMs) == 0 && CountWith("AiUpdateTickMs = 30 held: the game type could not be asked") == 1,
	      LinesWith("5670"));
	g_net = 0;
	SetPoll("MaxFrameRate", "0");
	int vt = -1;
	Check("apply: outside a network game the next revision applies what was held (AiUpdateTickMs 30, PlotYieldsOneCrossing 1, "
	      "ExperimentBriefMovement 1)",
	      CallsOf(from, Vp64Opt::kAiUpdateTickMs, &vt) == 1 && vt == 30 && CallsOf(from, Vp64Opt::kPlotYieldsOneCrossing) == 1 &&
	          CallsOf(from, Vp64Opt::kExperimentBriefMovement) == 1,
	      CallsText(from));
	// a new boot forgets the values in force (the features are set up from the new boot's)
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	Check("apply: a new boot of the options forgets the values the features ran with",
	      ProxyLive::Test::InForce(Vp64Opt::kAiUpdateTickMs) == -999);
}

// ---------------------------------------------------------------------------------------------- ticket 5732 (the next load)
Vp64Opt::Options g_newest;   // what the step before the last load gave the proxy's other users
void BeforeLoad(const char* trigger) { ProxyRtInt::LiveOptionsBeforeLoad(trigger, &g_newest); }

int Farm(size_t post)
{
	Vp64Opt::Options o;
	unsigned rev = 0;
	return PostValues(post, &o, &rev) ? o.value[Vp64Opt::kServerFarmFields] : -1;
}

unsigned PostRev(size_t post)
{
	Vp64Opt::Options o;
	unsigned rev = 9999;
	PostValues(post, &o, &rev);
	return rev;
}

int RunningFarm()
{
	int v = -999;
	return ProxyLive::RunningGameValue(Vp64Opt::kServerFarmFields, &v) ? v : -998;
}

// One load with ServerFarmFields at `from` in the running game and `to` in the file.
void LoadChange(int from, int to, const char* name)
{
	const size_t sinks = g_sinkCalls.size(), posts = ProxyRtInt::g_posts.size();
	const std::string n = std::string("load: ") + name + ": ";
	ProxyRtInt::g_lines.clear();
	SetPoll("ServerFarmFields", Str(to).c_str());
	Check((n + "a change in play reaches the server with the file's value, but no sink, and the running game keeps its value").c_str(),
	      ProxyRtInt::g_posts.size() == posts + 1 && Farm(posts) == to && g_sinkCalls.size() == sinks && RunningFarm() == from &&
	          LiveGet(Vp64Opt::kServerFarmFields) == to,
	      CallsText(sinks) + LinesWith("live"));
	Check((n + "one line says that it waits for the next game").c_str(),
	      CountWith(("[Renderer] ServerFarmFields = " + Str(to) + " takes effect from the next game started or loaded").c_str()) == 1,
	      LinesWith("live"));
	ProxyRtInt::g_lines.clear();
	BeforeLoad("ICvGame1::Read");
	int v = -999;
	Check((n + "the step before the load: the sink once with the new value, the same revision sent once more, the running game has it").c_str(),
	      CallsOf(sinks, Vp64Opt::kServerFarmFields, &v) == 1 && v == to && g_sinkCalls.size() == sinks + 1 &&
	          ProxyRtInt::g_posts.size() == posts + 2 && Farm(posts + 1) == to && PostRev(posts + 1) == PostRev(posts) &&
	          RunningFarm() == to,
	      CallsText(sinks) + LinesWith("live"));
	Check((n + "one line says that it acts").c_str(),
	      CountWith(("[Renderer] ServerFarmFields = " + Str(to) + " acts from this load on (ICvGame1::Read; the game before had " +
	                 Str(from) + ")").c_str()) == 1 && CountWith("LOUD") == 0,
	      LinesWith("live"));
	BeforeLoad("ICvGame1::Init");
	Check((n + "the next load with nothing changed: no sink, nothing sent").c_str(),
	      g_sinkCalls.size() == sinks + 1 && ProxyRtInt::g_posts.size() == posts + 2, LinesWith("live"));
}

void TestNextLoad()
{
	for (int i = 0; i <= Vp64Opt::kCount; ++i) g_sinkResult[i] = ProxyLive::kApplied;
	g_net = 0;
	// every option of the list: from the next load in the table, picture only (the step asks no network question)
	for (int k = 0; k < ProxyLive::kLoadOptionCount; ++k)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition(ProxyLive::kLoadOptions[k]);
		Check((std::string("load: ") + d.key + " is from the next load and picture only in the option table").c_str(),
		      d.live == Vp64Opt::kLiveNextLoad && d.multiplayer == Vp64Opt::kMpPictureOnly);
	}
	Check("load: the running game's value is kept for the options of the list only",
	      !ProxyLive::RunningGameValue(Vp64Opt::kAircraftDamageSmoke, NULL) && !ProxyLive::RunningGameValue(Vp64Opt::kMaxFrameRate, NULL));
	// 1. a start at 0: to 1 at one load, back to 0 at the next, and to 1 again
	Case c = Prepare("load0", false);
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	g_sinkCalls.clear();
	ProxyRtInt::g_posts.clear();
	BeforeLoad("ICvGame1::Init");
	Check("load: the first game after the boot, nothing changed: no sink, nothing sent (revision 0 goes with the first Update)",
	      g_sinkCalls.empty() && ProxyRtInt::g_posts.empty() && RunningFarm() == 0);
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	Check("load: then revision 0 at the first Update", ProxyRtInt::g_posts.size() == 1 && PostRev(0) == 0);
	LoadChange(0, 1, "a start at 0, then 1");
	LoadChange(1, 0, "1, then 0");
	LoadChange(0, 1, "0, then 1 again");
	// 2. a change that no poll has seen (made in the menu, where no Update runs): the step reads the file itself
	size_t sinks = g_sinkCalls.size(), posts = ProxyRtInt::g_posts.size();
	std::string why;
	ProxyRtInt::LiveOptionsSet("ServerFarmFields", "0", &why);
	BeforeLoad("ICvGame1::Read");
	int v = -999;
	Check("load: a change made in the menu counts at the very next load: the new revision, then the same one again",
	      CallsOf(sinks, Vp64Opt::kServerFarmFields, &v) == 1 && v == 0 && ProxyRtInt::g_posts.size() == posts + 2 &&
	          Farm(posts) == 0 && Farm(posts + 1) == 0 && PostRev(posts) == PostRev(posts + 1) && RunningFarm() == 0,
	      LinesWith("live"));
	// 3. two changes between two loads that cancel out: nothing at the load
	SetPoll("ServerFarmFields", "1");
	SetPoll("ServerFarmFields", "0");
	sinks = g_sinkCalls.size(), posts = ProxyRtInt::g_posts.size();
	BeforeLoad("ICvGame1::Read");
	Check("load: changed and changed back before the load: no sink, nothing sent", g_sinkCalls.size() == sinks &&
	      ProxyRtInt::g_posts.size() == posts && RunningFarm() == 0);
	// 4. an option of another group is not held back: AircraftDamageSmoke (group A since 5980) goes out at once, no part here
	ProxyRtInt::g_lines.clear();
	const int smoke = LiveGet(Vp64Opt::kAircraftDamageSmoke) ? 0 : 1;
	SetPoll("AircraftDamageSmoke", Str(smoke).c_str());
	Vp64Opt::Options o;
	unsigned rev = 0;
	Check("load: a change of AircraftDamageSmoke (group A) is sent at once with its new value",
	      ProxyRtInt::g_posts.size() == posts + 1 && PostValues(posts, &o, &rev) && o.value[Vp64Opt::kAircraftDamageSmoke] == smoke,
	      LinesWith("live"));
	BeforeLoad("ICvGame1::Read");
	Check("load: ... and the step before the load does nothing for it", ProxyRtInt::g_posts.size() == posts + 1 &&
	      g_sinkCalls.size() == sinks);
	// 5. a group A option changed in the menu together with it: sent before the load, applied by the next poll, not here
	ProxyRtInt::LiveOptionsSet("MaxFrameRate", "33", &why);
	BeforeLoad("ICvGame1::Read");
	Check("load: MaxFrameRate changed in the menu: no sink on the main thread", CallsOf(sinks, Vp64Opt::kMaxFrameRate) == 0);
	ProxyRtInt::LiveOptionsPollAt(g_applyClock += 2000);
	Check("load: ... its sink at the first poll after the load", CallsOf(sinks, Vp64Opt::kMaxFrameRate, &v) == 1 && v == 33,
	      CallsText(sinks));

	// 5b. FreeTerrainReserve, PackTerrain (5780) and LeaderScenesKept (5822), which the proxy itself takes before a load (proxy_terrainpool.cpp): the value
	// set in the menu counts for that very load, both ways, and the boot's value stays what it was
	for (int f = 1; f >= 0; --f)
	{
		ProxyRtInt::LiveOptionsSet("FreeTerrainReserve", Str(f).c_str(), &why);
		ProxyRtInt::LiveOptionsSet("PackTerrain", Str(f).c_str(), &why);
		ProxyRtInt::LiveOptionsSet("LeaderScenesKept", Str(f).c_str(), &why);
		BeforeLoad("ICvGame1::Read");
		Check(f ? "load: FreeTerrainReserve = 1 set in the menu counts at the very next load" :
		          "load: ... and 0 at the one after", g_newest.FreeTerrainReserve() == f && Get(Vp64Opt::kFreeTerrainReserve) == 0);
		Check(f ? "load: PackTerrain = 1 set in the menu counts at the very next load" :
		          "load: ... and 0 at the one after (PackTerrain)", g_newest.PackTerrain() == f && Get(Vp64Opt::kPackTerrain) == 0);
		Check(f ? "load: LeaderScenesKept = 1 set in the menu counts at the very next load" :
		          "load: ... and 0 at the one after (LeaderScenesKept)",
		      g_newest.LeaderScenesKept() == f && Get(Vp64Opt::kLeaderScenesKept) == 0);
	}
	// ---- negative: both sides keep the old value together
	// 6. the change was never sent (the menu) and the post fails at this load and at the next one: nothing is switched
	ProxyRtInt::LiveOptionsSet("ServerFarmFields", "1", &why);
	for (int i = 0; i < 2; ++i)
	{
		sinks = g_sinkCalls.size(), posts = ProxyRtInt::g_posts.size();
		ProxyRtInt::g_postRefuse = 1;
		ProxyRtInt::g_lines.clear();
		BeforeLoad("ICvGame1::Read");
		Check(i ? "load (negative): the post fails at the second load too: the game's side is at the old value again"
		        : "load (negative): the post fails: the game's side gets the old value back before the load goes on",
		      ProxyRtInt::g_postRefuse == 0 && CallsOf(sinks, Vp64Opt::kServerFarmFields, &v) == 2 && v == 0 &&
		          ProxyRtInt::g_posts.size() == posts && RunningFarm() == 0,
		      CallsText(sinks) + LinesWith("live"));
		Check("load (negative): one LOUD line names the option and the value both keep",
		      CountWith("LOUD: live: [Renderer] ServerFarmFields = 1 NOT taken at this load") == 1 &&
		          CountWith("the game and the server both keep 0") == 1,
		      LinesWith("live"));
	}
	// 7. the server has the revision already (sent in play), and only the word that a load begins fails: the same, and that
	// word is not sent later by the poll
	ProxyRtInt::LiveOptionsPollAt(g_applyClock += 2000);
	sinks = g_sinkCalls.size(), posts = ProxyRtInt::g_posts.size();
	Check("load: the revision is sent by the next poll", posts > 0 && Farm(posts - 1) == 1);
	ProxyRtInt::g_postRefuse = 1;
	BeforeLoad("ICvGame1::Read");
	Check("load (negative): the server has the value but no word of the load: the game's side keeps the old value",
	      CallsOf(sinks, Vp64Opt::kServerFarmFields, &v) == 2 && v == 0 && ProxyRtInt::g_posts.size() == posts && RunningFarm() == 0,
	      CallsText(sinks));
	ProxyRtInt::LiveOptionsPollAt(g_applyClock += 2000);
	Check("load (negative): nothing more is sent in play", ProxyRtInt::g_posts.size() == posts, LinesWith("live"));
	// 8. the game's side refuses: the server is not told; then it works again
	g_sinkResult[Vp64Opt::kServerFarmFields] = ProxyLive::kRefused;
	ProxyRtInt::g_lines.clear();
	BeforeLoad("ICvGame1::Read");
	Check("load (negative): a refusing sink: nothing sent, the running game keeps 0, LOUD",
	      ProxyRtInt::g_posts.size() == posts && RunningFarm() == 0 && CountWith("NOT taken at this load") == 1, LinesWith("live"));
	g_sinkResult[Vp64Opt::kServerFarmFields] = ProxyLive::kApplied;
	BeforeLoad("ICvGame1::Read");
	Check("load: the load after the failures takes the value on both sides", RunningFarm() == 1 &&
	      ProxyRtInt::g_posts.size() == posts + 1 && Farm(posts) == 1);

	// 9. a start at 1 (the release's setting): to 0 at the next load, then 1
	c = Prepare("load1", false);
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");   // writes the default file
	WriteAll(c.opt, "[Renderer]\r\nServerFarmFields = 1\r\n");
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	Check("load: a new boot forgets the running game's value and takes its own", RunningFarm() == 1);
	ProxyRtInt::LiveOptionsPollAt(g_applyClock += 2000);
	LoadChange(1, 0, "a start at 1, then 0");
	LoadChange(0, 1, "0, then 1");
}
#endif

// ---------------------------------------------------------------------------------------------- ticket 5912 (an unfinished file)
#ifndef VP_OPTIONS_BOOT_OLD
bool SameValues(const Vp64Opt::Options& a)
{
	Vp64Opt::Options now;
	unsigned rev = 0;
	ProxyRtInt::LiveOptionsValues(&now, &rev);
	return Vp64Opt::CountChanges(a, now) == 0;
}

FILETIME TimeOf(const std::string& path)
{
	WIN32_FILE_ATTRIBUTE_DATA d;
	memset(&d, 0, sizeof(d));
	GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &d);
	return d.ftLastWriteTime;
}

void SetTime(const std::string& path, const FILETIME& ft)
{
	HANDLE h = CreateFileA(path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) return;
	SetFileTime(h, NULL, NULL, &ft);
	CloseHandle(h);
}

// The test's clock runs faster than the file system's: every save gets a time of its own.
void Save(const std::string& path, const std::string& text)
{
	static ULONGLONG n = 0;
	WriteAll(path, text);
	ULARGE_INTEGER u;
	const FILETIME ft = TimeOf(path);
	u.LowPart = ft.dwLowDateTime;
	u.HighPart = ft.dwHighDateTime;
	u.QuadPart += ++n * 10000000;   // n seconds
	FILETIME own;
	own.dwLowDateTime = u.LowPart;
	own.dwHighDateTime = u.HighPart;
	SetTime(path, own);
}

void SaveSwap(const std::string& path, const char* from, const char* to)
{
	Swap(path, from, to);
	Save(path, ReadAll(path));
}

// Ticket 5924: the two music options changed by hand in the file (two equal looks) reach the sinks the menu's change reaches
void TestMusicByHand()
{
	Case c = Prepare("musichand", false);
	Save(c.opt, "[Extras]\r\nEnableVisualAdditions = 1\r\nLeaderWarThemeAtWar = 0\r\nFixMusicKeptSound = 1\r\n");
	ProxyLive::Test::Reset();
	for (int i = 0; i <= Vp64Opt::kCount; ++i) g_sinkResult[i] = ProxyLive::kApplied;
	g_net = 0;
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	unsigned long& t = g_applyClock;
	ProxyRtInt::LiveOptionsPollAt(t += 5000);
	const size_t from = g_sinkCalls.size();
	Save(c.opt, "[Extras]\r\nEnableVisualAdditions = 1\r\nLeaderWarThemeAtWar = 1\r\nFixMusicKeptSound = 0\r\n");
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	const bool none = g_sinkCalls.size() == from;
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	int vl = -1, vk = -1;
	Check("apply: LeaderWarThemeAtWar and FixMusicKeptSound edited by hand: no sink at the first look, each sink once at the second",
	      none && CallsOf(from, Vp64Opt::kLeaderWarThemeAtWar, &vl) == 1 && vl == 1 &&
	          CallsOf(from, Vp64Opt::kFixMusicKeptSound, &vk) == 1 && vk == 0 && g_sinkCalls.size() == from + 2,
	      CallsText(from) + LinesWith("live"));
}

void TestUnfinished()
{
	Case c = Prepare("unfinished", false);
	// a player's file: options of several groups away from their defaults (B, A, a must-match one, E, a text)
	const std::string full = "[Renderer]\r\nServerCities = 1\r\nServerLandmarks = 1\r\nServerFarmFields = 1\r\n[Performance]\r\n"
	                         "HiddenEmbarks = 1\r\n[Logs]\r\nKeepRuns = 7\r\n[Shell]\r\nWindowTitlePrefix = \"Mine \"\r\n[Performance]\r\n"
	                         "MaxFrameRate = 45\r\n";
	Save(c.opt, full);
	ProxyLive::Test::Reset();
	for (int i = 0; i <= Vp64Opt::kCount; ++i) g_sinkResult[i] = ProxyLive::kApplied;
	g_net = 0;
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	unsigned long& t = g_applyClock;
	t += 5000;
	ProxyRtInt::LiveOptionsPollAt(t);
	Vp64Opt::Options boot;
	unsigned rev = 0;
	ProxyRtInt::LiveOptionsValues(&boot, &rev);
	Check("unfinished: the test's file is in force", LiveGet(Vp64Opt::kMaxFrameRate) == 45 && LiveGet(Vp64Opt::kServerCities) == 1 &&
	      LiveGet(Vp64Opt::kHiddenEmbarks) == 1 && LiveGet(Vp64Opt::kKeepRuns) == 7 && rev == 0);
	std::string why;

	// 1. nothing in the file: every value stays, one LOUD line for the whole time, a menu change is refused with the reason
	const char* const blank[] = {"", "\r\n \t\r\n", "\xEF\xBB\xBF\r\n"};
	for (int k = 0; k < 3; ++k)
	{
		const std::string n = "unfinished: empty file " + Str(k) + ": ";
		ProxyRtInt::g_lines.clear();
		const size_t posts = ProxyRtInt::g_posts.size(), sinks = g_sinkCalls.size();
		Save(c.opt, blank[k]);
		bool same = true;
		for (int i = 0; i < 5; ++i)
		{
			ProxyRtInt::LiveOptionsPollAt(t += 1000);
			same = same && SameValues(boot);
		}
		Check((n + "no option changes, no revision, nothing sent, no sink").c_str(), same && LiveRev() == 0 &&
		      ProxyRtInt::g_posts.size() == posts && g_sinkCalls.size() == sinks, LinesWith("live"));
		Check((n + "one LOUD line for five looks").c_str(), CountWith("LOUD: live:") == 1 && CountWith("is empty") == 1, LinesWith("live"));
		Check((n + "a menu change is refused with the reason, the file untouched").c_str(),
		      !ProxyRtInt::LiveOptionsSet("MaxFrameRate", "30", &why) && Has(why, "is empty") &&
		      Has(why, "delete the file") && ReadAll(c.opt) == blank[k], why);
		ProxyRtInt::LiveOptionsPollAt(t += 1000);
		Save(c.opt, full);
		ProxyRtInt::LiveOptionsPollAt(t += 1000);
		ProxyRtInt::LiveOptionsPollAt(t += 1000);
		Check((n + "the whole file back: still nothing changed").c_str(), SameValues(boot) && LiveRev() == 0, LinesWith("live"));
	}

	// 2. cut off inside a number, whole at the next look: the cut values never act; the complete edit does, once
	const std::string edited = full.substr(0, full.size() - 4) + "60\r\n; the end\r\n";
	const size_t cutAt = edited.find("60\r\n") + 1;
	size_t sinks = g_sinkCalls.size();
	Save(c.opt, edited.substr(0, cutAt));
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: a number cut off (6 of 60): not applied at the first look", SameValues(boot) && LiveRev() == 0, LinesWith("live"));
	Save(c.opt, edited);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: the file went on: not applied before a second look agrees", SameValues(boot) && LiveRev() == 0, LinesWith("live"));
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	int v = -1;
	Check("unfinished: the whole edit: one revision, one sink call with 60, nothing else changed", LiveRev() == 1 &&
	      LiveGet(Vp64Opt::kMaxFrameRate) == 60 && LiveGet(Vp64Opt::kServerCities) == 1 && LiveGet(Vp64Opt::kKeepRuns) == 7 &&
	          g_sinkCalls.size() == sinks + 1 && CallsOf(sinks, Vp64Opt::kMaxFrameRate, &v) == 1 && v == 60,
	      CallsText(sinks) + LinesWith("live"));
	// ... cut between two lines (the options of the missing lines, one of them must match in a network game)
	Vp64Opt::Options now;
	ProxyRtInt::LiveOptionsValues(&now, &rev);
	Save(c.opt, edited.substr(0, edited.find("ServerLandmarks")));
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	const bool kept = SameValues(now);
	Save(c.opt, edited);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: cut between two lines at one look: no value changes", kept && SameValues(now) && LiveRev() == 1, LinesWith("live"));

	// 3. the same size and the same time, another content (writes within one tick of the file system's clock), also the same
	// as the text read last: the change is seen, and the two looks do not agree
	std::string a = edited, b = edited;
	a.replace(cutAt - 1, 2, "16");
	b.replace(cutAt - 1, 2, "75");
	Save(c.opt, edited);
	const FILETIME when = TimeOf(c.opt);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);   // read, nothing changed: this time and size are known now
	WriteAll(c.opt, a);
	SetTime(c.opt, when);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	WriteAll(c.opt, b);
	SetTime(c.opt, when);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: another content of the same size and time at the second look: nothing yet", SameValues(now) && LiveRev() == 1,
	      LinesWith("live"));
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: ... and the last content acts when a further look agrees", LiveGet(Vp64Opt::kMaxFrameRate) == 75 && LiveRev() == 2);

	// 4. a finished edit acts at the second look after it (at most 2 s); looks closer together do not count as two
	SaveSwap(c.opt, "MaxFrameRate = 75", "MaxFrameRate = 80");
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	ProxyRtInt::LiveOptionsPollAt(t + 999);
	Check("unfinished: less than a second after the first look: not yet", LiveGet(Vp64Opt::kMaxFrameRate) == 75);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: a second after it: in force", LiveGet(Vp64Opt::kMaxFrameRate) == 80 && LiveRev() == 3, LinesWith("live"));

	// 5. a menu change between the two looks of a hand edit: in force at once and alone; the edit follows; both are in the file
	SaveSwap(c.opt, "MaxFrameRate = 80", "MaxFrameRate = 50");
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: the menu's change between two looks is written", ProxyRtInt::LiveOptionsSet("ServerCities", "0", &why), why);
	ProxyRtInt::LiveOptionsPollAt(t += 10);
	Check("unfinished: ... in force at the next poll, without the edit", LiveGet(Vp64Opt::kServerCities) == 0 &&
	      LiveGet(Vp64Opt::kMaxFrameRate) == 80 && LiveRev() == 4, LinesWith("live"));
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: ... then the edit, and the menu's change stays", LiveGet(Vp64Opt::kServerCities) == 0 &&
	      LiveGet(Vp64Opt::kMaxFrameRate) == 50 && LiveRev() == 5 && Has(ReadAll(c.opt), "ServerCities = 0\r\n") &&
	          Has(ReadAll(c.opt), "MaxFrameRate = 50\r\n"),
	      LinesWith("live"));
	// ... and a menu change whose file is cut off before the poll reads it: in force all the same
	Check("unfinished: a menu change, then a cut file", ProxyRtInt::LiveOptionsSet("MaxFrameRate", "55", &why), why);
	const std::string whole = ReadAll(c.opt);
	Save(c.opt, "[Renderer]\r\nServerCi");
	ProxyRtInt::LiveOptionsPollAt(t += 10);
	Check("unfinished: ... the change is in force, nothing else changed", LiveGet(Vp64Opt::kMaxFrameRate) == 55 && LiveRev() == 6 &&
	      LiveGet(Vp64Opt::kServerLandmarks) == 1 && LiveGet(Vp64Opt::kKeepRuns) == 7, LinesWith("live"));
	Save(c.opt, whole);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: ... and stays with the whole file", LiveGet(Vp64Opt::kMaxFrameRate) == 55 && LiveRev() == 6);

	// 6. an editor that deletes and renames, and one that locks the file: the values stay, one LOUD line each
	ProxyRtInt::LiveOptionsValues(&now, &rev);
	const std::string tmp = c.opt + ".new";
	WriteAll(tmp, whole + "; saved again\r\n");
	ProxyRtInt::g_lines.clear();
	DeleteFileA(c.opt.c_str());
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	MoveFileA(tmp.c_str(), c.opt.c_str());
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: deleted and renamed back: no value changes, one LOUD line", SameValues(now) && LiveRev() == rev &&
	      CountWith("LOUD: live:") == 1, LinesWith("live"));
	SaveSwap(c.opt, "MaxFrameRate = 55", "MaxFrameRate = 65");
	HANDLE h = CreateFileA(c.opt.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	ProxyRtInt::g_lines.clear();
	for (int i = 0; i < 3; ++i) ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: a locked file: no value changes, one LOUD line for three looks", h != INVALID_HANDLE_VALUE && SameValues(now) &&
	      CountWith("LOUD: live:") == 1 && CountWith("cannot be read") == 1, LinesWith("live"));
	CloseHandle(h);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: ... unlocked: one look is not enough", SameValues(now));
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Check("unfinished: ... the second look takes the edit", LiveGet(Vp64Opt::kMaxFrameRate) == 65 && LiveRev() == rev + 1);

	// 7. the promise of docs/OPTIONS.md stays: a line commented out, or no line at all, is the default
	Save(c.opt, DefaultText());
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	ProxyRtInt::LiveOptionsPollAt(t += 1000);
	Vp64Opt::Options def;
	Check("unfinished: a complete file with comments only gives the defaults", SameValues(def) && LiveRev() == rev + 2, LinesWith("live"));

	// 8. before a load no poll runs: a hand edit is looked at twice there, a menu change needs no wait
	ProxyRtInt::LiveOptionsSet("MaxFrameRate", "31", &why);
	DWORD ms = GetTickCount();
	BeforeLoad("ICvGame1::Read");
	ms = GetTickCount() - ms;
	Check("unfinished: a menu change before a load counts at once", g_newest.MaxFrameRate() == 31 && ms < 900, Str((int)ms) + " ms");
	SaveSwap(c.opt, "MaxFrameRate = 31", "MaxFrameRate = 32");
	ms = GetTickCount();
	BeforeLoad("ICvGame1::Read");
	ms = GetTickCount() - ms;
	Check("unfinished: a hand edit before a load counts after two looks a second apart", g_newest.MaxFrameRate() == 32 && ms >= 900,
	      Str((int)ms) + " ms");
	ms = GetTickCount();
	BeforeLoad("ICvGame1::Read");
	ms = GetTickCount() - ms;
	Check("unfinished: an unchanged file before a load: no wait", ms < 900, Str((int)ms) + " ms");
}
#endif
}  // namespace

// ------------------------------------------------------------------------------- ticket 5731 (a switch the server refused)
#ifndef VP_OPTIONS_BOOT_OLD
int g_entryAtWrite = -1;   // whether the entry was there when the file had been written (RefusedInProcess's order, live-options.md 6.6)
void AtWrite(const char* line)
{
	if (strstr(line, "ServerUnits = 0 written to"))
		g_entryAtWrite = ProxyLive::RefusedInProcess(Vp64Opt::kServerUnits, NULL, NULL, NULL) ? 1 : 0;
}

void TestRefused()
{
	Case c = Prepare("refused", false);
	ProxyLive::Test::Reset();
	for (int i = 0; i <= Vp64Opt::kCount; ++i) g_sinkResult[i] = ProxyLive::kApplied;
	g_net = 0;
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	SetPoll("ServerUnits", "0");
	size_t from = g_sinkCalls.size();
	SetPoll("ServerUnits", "1");
	Check("refused: before it the switch on is handed on as any", CallsOf(from, Vp64Opt::kServerUnits) == 1 &&
	      !ProxyLive::RefusedInProcess(Vp64Opt::kServerUnits, NULL, NULL, NULL));
	const unsigned rev = LiveRev();
	from = g_sinkCalls.size();
	ProxyRtInt::g_lines.clear();
	ProxyRtInt::g_onLine = AtWrite;
	ProxyLive::Refuse(Vp64Opt::kServerUnits, 1, "the test's reason", "the-report");
	ProxyRtInt::g_onLine = NULL;
	int value = -1;
	std::string why, report;
	Check("refused: the entry (value, sentence, report) exists before the file is written back",
	      g_entryAtWrite == 1 && ProxyLive::RefusedInProcess(Vp64Opt::kServerUnits, &value, &why, &report) && value == 1 &&
	          why == "the test's reason" && report == "the-report" &&
	          !ProxyLive::RefusedInProcess(Vp64Opt::kServerCombat, NULL, NULL, NULL),
	      LinesWith("5731"));
	Check("refused: one LOUD line with the reason and the report; the file gives 0",
	      CountWith("LOUD: live: [Renderer] ServerUnits = 1 was REFUSED by the server: the test's reason") == 1 &&
	          CountWith("(report: the-report)") == 1 && Has(ReadAll(c.opt), "\r\nServerUnits = 0\r\n"),
	      LinesWith("5731"));
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	Check("refused: the write made one revision with ServerUnits 0, and the proxy's side was switched off",
	      LiveRev() == rev + 1 && LiveGet(Vp64Opt::kServerUnits) == 0 && CallsOf(from, Vp64Opt::kServerUnits, &value) == 1 && value == 0,
	      CallsText(from));
	// the same value again: no sink, the same sentence, the file set back within the step, its revision at the next poll
	from = g_sinkCalls.size();
	ProxyRtInt::g_lines.clear();
	SetPoll("ServerUnits", "1");
	Check("refused: a later 1 reaches no sink and is refused with the same sentence",
	      CallsOf(from, Vp64Opt::kServerUnits) == 0 &&
	          CountWith("LOUD: live: [Renderer] ServerUnits = 1 NOT applied: the test's reason (refused earlier in this session); the "
	                    "feature keeps 0") == 1,
	      LinesWith("ServerUnits"));
	Check("refused: ... and the file is back at 0 (written inside the apply step)", Has(ReadAll(c.opt), "\r\nServerUnits = 0\r\n") &&
	      LiveRev() == rev + 2 && LiveGet(Vp64Opt::kServerUnits) == 1);
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	Check("refused: ... which the next poll reads as one more revision, with nothing to do",
	      LiveRev() == rev + 3 && LiveGet(Vp64Opt::kServerUnits) == 0 && CallsOf(from, Vp64Opt::kServerUnits) == 0);
	// the player had set 0 already when the refusal came: nothing written, no revision
	const std::string before = ReadAll(c.opt);
	ProxyLive::Refuse(Vp64Opt::kServerUnits, 1, "the test's reason", "");
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	Check("refused: with 0 in the file already: the file and the revision as they were",
	      ReadAll(c.opt) == before && LiveRev() == rev + 3);
	// a file that cannot be written
	ProxyRtInt::LiveOptionsSet("ServerUnits", "1", &why);
	SetFileAttributesA(c.opt.c_str(), FILE_ATTRIBUTE_READONLY);
	ProxyRtInt::g_lines.clear();
	ProxyLive::Refuse(Vp64Opt::kServerUnits, 1, "the test's reason", "");
	Check("refused (negative): a read-only file: LOUD, the line says what the next start does, the entry stays",
	      CountWith("LOUD: live: [Renderer] ServerUnits could not be set back to 0 in the options file") == 1 &&
	          CountWith("the file still gives 1, and the next start of the game tries it") == 1 &&
	          ProxyLive::RefusedInProcess(Vp64Opt::kServerUnits, NULL, NULL, NULL),
	      LinesWith("5731"));
	from = g_sinkCalls.size();
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	Check("refused (negative): ... and the 1 that stays in the file is refused once, not at every poll",
	      CallsOf(from, Vp64Opt::kServerUnits) == 0 && CountWith("ServerUnits = 1 NOT applied") == 1, LinesWith("ServerUnits"));
	SetFileAttributesA(c.opt.c_str(), FILE_ATTRIBUTE_NORMAL);
	// the server's file: its own process id, the option's name, the lines
	Vp64Opt::Id id = Vp64Opt::kCount;
	std::string detail;
	const std::string good = "pid=4242\nkey=ServerUnits\nvalue=1\nwhy=a = b\ndetail=units: pre-check\n";
	Check("refused: the server's file is read", ProxyLive::ParseRefused(good, 4242, &id, &value, &why, &detail) &&
	      id == Vp64Opt::kServerUnits && value == 1 && why == "a = b" && detail == "units: pre-check");
	Check("refused (negative): another server's file, an unknown option, no sentence, an empty file: not used",
	      !ProxyLive::ParseRefused(good, 4243, &id, &value, &why, &detail) &&
	          !ProxyLive::ParseRefused("pid=1\nkey=NoSuchKey\nvalue=1\nwhy=x\n", 1, &id, &value, &why, &detail) &&
	          !ProxyLive::ParseRefused("pid=1\nkey=ServerUnits\nvalue=1\n", 1, &id, &value, &why, &detail) &&
	          !ProxyLive::ParseRefused("", 0, &id, &value, &why, &detail));
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	Check("refused: a new boot of the options in this process keeps the entry",
	      ProxyLive::RefusedInProcess(Vp64Opt::kServerUnits, NULL, NULL, NULL));
	ProxyLive::Test::Reset();
}

// Ticket 5834: "<key> <running> <ends>;" for every option that is not in effect; a sentence that is none is named.
std::string Idle()
{
	std::string out;
	Vp64Opt::Options now;
	unsigned rev = 0;
	ProxyRtInt::LiveOptionsValues(&now, &rev);
	for (int i = 0; i < Vp64Opt::kCount; ++i)
	{
		ProxyLive::Ineffect e = {-99, (ProxyLive::Ends)0, NULL};
		if (!ProxyLive::NotInEffect((Vp64Opt::Id)i, now, &e)) continue;
		out += std::string(Vp64Opt::Definition((Vp64Opt::Id)i).key) + " " + Str(e.running) + " " + Str((int)e.ends) +
		       (e.why && strlen(e.why) > 20 && e.why[strlen(e.why) - 1] == '.' ? "" : " no sentence") + ";";
	}
	return out;
}

void TestNotInEffect()
{
	Case c = Prepare("ineffect", false);
	ProxyLive::Test::Reset();
	for (int i = 0; i <= Vp64Opt::kCount; ++i) g_sinkResult[i] = ProxyLive::kApplied;
	for (int i = 0; i < Vp64Opt::kCount; ++i) g_givenUpAs[i] = ProxyLive::kInEffect;
	g_net = 0;
	ProxyRtInt::OptionsBoot(c.x64, false, "stock session: test");
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	unsigned mark = ProxyLive::NotInEffectMark();
	Check("ineffect: a healthy start: nothing", Idle().empty(), Idle());
	SetPoll("MaxFrameRate", "48");
	SetPoll("ServerPath", "1");
	SetPoll("ServerArc", "1");
	Check("ineffect: values that are taken: nothing, the same mark", Idle().empty() && ProxyLive::NotInEffectMark() == mark, Idle());
	// a value a feature refuses
	g_sinkResult[Vp64Opt::kMaxFrameRate] = ProxyLive::kRefused;
	SetPoll("MaxFrameRate", "60");
	Check("ineffect: a refused value: the one that stays, until the next start; a new mark",
	      Idle() == "MaxFrameRate 48 1;" && ProxyLive::NotInEffectMark() != mark, Idle());
	mark = ProxyLive::NotInEffectMark();
	SetPoll("KeepRuns", "7");
	SetPoll("AiUpdateTickMs", "5");
	Check("ineffect: ... it stays while others change", Idle() == "MaxFrameRate 48 1;" && ProxyLive::NotInEffectMark() == mark, Idle());
	SetPoll("MaxFrameRate", "48");
	Check("ineffect: ... and goes with the value in use; a new mark", Idle().empty() && ProxyLive::NotInEffectMark() != mark, Idle());
	SetPoll("MaxFrameRate", "0");
	Check("ineffect: a refused 0 is said too", Idle() == "MaxFrameRate 48 1;", Idle());
	g_sinkResult[Vp64Opt::kMaxFrameRate] = ProxyLive::kApplied;
	SetPoll("MaxFrameRate", "30");
	Check("ineffect: another value, taken: nothing", Idle().empty(), Idle());
	// a value held in a network game. Until ticket 5936 this check wanted nothing here ("an ordinary wait"); its acceptance
	// has the menu name it: "a value held because a network or hot seat game runs (group A, held)".
	g_net = 1;
	SetPoll("AiSkipVisualDrain", "2");
	Check("ineffect: a value held in a network game: the one that stays", Idle() == "AiSkipVisualDrain 0 2;", Idle());
	g_net = 0;
	SetPoll("AiSkipVisualDrain", "0");
	// the functions given up: each cause, each option
	const std::string file = ReadAll(c.opt);
	const unsigned rev = LiveRev();
	const size_t lines = ProxyRtInt::g_lines.size(), calls = g_sinkCalls.size();
	for (int why = ProxyLive::kWhyFightPart; why < ProxyLive::kWhyNotCount; ++why)
	{
		const Vp64Opt::Id id = why == ProxyLive::kWhyOverlay ? Vp64Opt::kServerArc : Vp64Opt::kServerCombat;
		mark = ProxyLive::NotInEffectMark();
		g_givenUpAs[id] = (ProxyLive::WhyNot)why;
		const std::string want = why == ProxyLive::kWhyOverlay ? "ServerArc 0 2;" : "ServerCombat 0 1;";
		Check(("ineffect: cause " + Str(why) + ": named, a new mark").c_str(), Idle() == want && ProxyLive::NotInEffectMark() != mark, Idle());
		mark = ProxyLive::NotInEffectMark();
		g_givenUpAs[id] = ProxyLive::kInEffect;
		Check(("ineffect: cause " + Str(why) + " over: nothing, a new mark").c_str(),
		      Idle().empty() && ProxyLive::NotInEffectMark() != mark, Idle());
	}
	g_givenUpAs[Vp64Opt::kServerPath] = g_givenUpAs[Vp64Opt::kServerArc] = ProxyLive::kWhyOverlay;
	Check("ineffect: two at a time", Idle().find("ServerPath 0 2;") != std::string::npos && Idle().find("ServerArc 0 2;") != std::string::npos,
	      Idle());
	Check("ineffect: no revision, no line, no sink, the file as it was", ReadAll(c.opt) == file && LiveRev() == rev &&
	      ProxyRtInt::g_lines.size() == lines && g_sinkCalls.size() == calls);
	SetPoll("ServerPath", "0");
	Check("ineffect: 0 chosen: in effect", Idle() == "ServerArc 0 2;", Idle());
	g_givenUpAs[Vp64Opt::kServerPath] = g_givenUpAs[Vp64Opt::kServerArc] = ProxyLive::kInEffect;
	// the server's refusal is told by RefusedInProcess alone
	SetPoll("ServerUnits", "0");
	SetPoll("ServerUnits", "1");
	ProxyLive::Refuse(Vp64Opt::kServerUnits, 1, "the test's reason", "");
	Check("ineffect: the value the server refused, its line not read back yet: not said here", Idle().empty(), Idle());
	ProxyRtInt::LiveOptionsPollAt(++g_applyClock);
	SetPoll("ServerUnits", "1");
	Check("ineffect: ... nor when it is set again", Idle().empty(), Idle());
	ProxyLive::Test::Reset();
}
#endif

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		printf("usage: options_boot_test <scratch dir> [-v] [--expect-fail]\n");
		return 2;
	}
	g_root = argv[1];
	for (int i = 2; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-v")) ProxyRtInt::g_verbose = true;
		if (!strcmp(argv[i], "--expect-fail")) g_expectFail = true;
	}
	CreateDirectoryA(g_root.c_str(), NULL);
#ifdef VP_OPTIONS_BOOT_OLD
	Old();
#else
	TestParseSet();
	TestTextWithSet();
	TestGuardWhy();
	TestBoot();
	TestLive();   // ticket 5668
	TestApply();  // ticket 5670
	TestNextLoad();  // ticket 5732
	TestUnfinished();   // ticket 5912
	TestMusicByHand();  // ticket 5924
	TestRefused();   // ticket 5731
	TestNotInEffect();  // ticket 5834
	if (g_expectFail) Check("the deliberate failure of --expect-fail (FAIL line)", false, "expected");
#endif
	printf("options_boot_test: %d/%d checks passed\n", g_pass, g_total);
	return g_pass == g_total ? 0 : 1;
}
