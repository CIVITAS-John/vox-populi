// proxy_options.cpp - the proxy's part of the options file (one-off 9042, decisions D89 and D88). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// At a mode=on boot the proxy, the only part of the patch inside the EXE and so the only one that sees the player's own
// Documents folder (the EXE's, redirected per test instance by the harness's shim), finds VP64Options.ini, creates it
// with the commented defaults when it is missing, reads it, logs every warning and every value in vpproxy.log, and
// hands the file's path to the server as the server.cfg line options_file=<UTF-8 path>. The server reads the same
// file with the same code (server/src/srv_options.cpp). Loader and rules: options/include/vp64_options.h; design:
// research/07-architecture-decisions/options-file.md. Toolchain: clang-cl -m32, VC9 headers (proxy_rt_internal.h).
//
// Ticket 0624: in a D33 session (config.ini in the patch's configuration) a missing file is created with the release's
// option set (<x64_dir>\release-options.txt, ticket 0574) and ServerRenderer = 1, or not at all when that set is missing
// or unusable; and OptionsGuard, called once by Boot (proxy_rt.cpp) right after OptionsBoot, refuses a D33 boot whose
// options say ServerRenderer = 0 (proxy_options.h). Offline test: proxy/tests/options_boot/.
//
// Ticket 5668: the live path (proxy_options.h, "the one path of a live change"): the watch, the values in force with their
// revision, the message to the server and the menu's writer. Offline test: proxy/tests/options_boot/ too.
#include "proxy_options.h"
#include "vp64_options.h"
#include "vp64_ini_writer.h"  // ticket 5668: the live path (watch, live read, writer, message)
#include "proxy_live_apply.h"  // ticket 5670: the proxy's apply step (ProxyLiveApply)
#include "proxy_u8.h"  // ticket 0920: the release set's path is UTF-8
#include <windows.h>
#include <string.h>

namespace ProxyRtInt  // proxy_rt_internal.h (declared here, as proxy_shell.cpp does, so that the offline test of ticket
{                     // 0624 needs no generated header; a signature that differs fails the proxy's link)
void Log(const char* fmt, ...);
std::string OptionsBoot(const std::string& x64Dir, bool d33, const std::string& sessionWhy);
std::string OptionsGuard(bool d33, const std::string& sessionWhy, bool writesServerCfg);
std::string CompositeGuard(bool d33, const std::string& sessionWhy, bool writesServerCfg, const char* refused);
const Vp64Opt::Options& ProxyOptions();
}  // namespace ProxyRtInt

// ================================================================================================ ticket 0624 (pure)
namespace ProxyOptions
{
namespace
{
bool IsName(const std::string& s)
{
	if (s.empty() || s.size() > 64) return false;
	for (size_t i = 0; i < s.size(); ++i)
	{
		const char c = s[i];
		const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
		if (!(letter || (i > 0 && ((c >= '0' && c <= '9') || c == '_')))) return false;
	}
	return true;
}

bool IsWhole(const std::string& s, int* v)
{
	const size_t f = (!s.empty() && s[0] == '-') ? 1 : 0;
	if (s.size() <= f || s.size() - f > 9) return false;
	long n = 0;
	for (size_t i = f; i < s.size(); ++i)
	{
		if (s[i] < '0' || s[i] > '9') return false;
		n = n * 10 + (s[i] - '0');
	}
	*v = f ? -(int)n : (int)n;
	return true;
}

// As Inno Setup's Trim: spaces and control characters at both ends.
std::string TrimCtl(const std::string& s)
{
	size_t a = 0, b = s.size();
	while (a < b && (unsigned char)s[a] <= ' ') ++a;
	while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
	return s.substr(a, b - a);
}

bool SameText(const char* a, const std::string& b) { return _stricmp(a, b.c_str()) == 0; }

std::string Num(int v)
{
	char b[16];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "%d", v);
	return b;
}

// Replaces the option's commented default line "; Key = <default>" (a whole line, followed by an empty line or the
// end of the text, which no help line is: help lines are followed by the next comment line) by "Key = <value>".
bool SetLine(std::string& text, const Vp64Opt::Def& d, int value, std::string* why)
{
	const std::string needle = std::string("; ") + d.key + " = " + Num(d.defaultValue) + "\r\n";
	size_t found = std::string::npos;
	int n = 0;
	for (size_t p = text.find(needle); p != std::string::npos; p = text.find(needle, p + 1))
	{
		if (p > 0 && text[p - 1] != '\n') continue;
		const size_t after = p + needle.size();
		if (after != text.size() && text.compare(after, 2, "\r\n") != 0) continue;
		found = p;
		++n;
	}
	if (n != 1)
	{
		*why = "the default file's text has " + Num(n) + " commented default line(s) \"; " + d.key + " = " +
		       Num(d.defaultValue) + "\" (one expected)";
		return false;
	}
	text.replace(found, needle.size(), std::string(d.key) + " = " + Num(value) + "\r\n");
	return true;
}
}  // namespace

bool ParseSet(const char* text, size_t len, std::vector<SetRow>* rows, std::string* why)
{
	rows->clear();
	why->clear();
	size_t i = (len >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) ? 3 : 0;
	int lineNo = 0;
	while (i < len)
	{
		size_t e = i;
		while (e < len && text[e] != '\n') ++e;
		std::string line(text + i, e - i);
		i = e + 1;
		++lineNo;
		if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
		const std::string where = "line " + Num(lineNo) + ": ";
		if (line.find('\0') != std::string::npos)
		{
			*why = where + "a NUL byte (not a text file)";
			return false;
		}
		const std::string t = TrimCtl(line);
		if (t.empty() || t[0] == '#') continue;
		std::vector<std::string> f;
		size_t a = 0;
		for (;;)
		{
			const size_t tab = line.find('\t', a);
			f.push_back(TrimCtl(line.substr(a, tab == std::string::npos ? std::string::npos : tab - a)));
			if (tab == std::string::npos) break;
			a = tab + 1;
		}
		SetRow r;
		if (f.size() != 3 || !IsName(f[0]) || !IsName(f[1]) || !IsWhole(f[2], &r.value))
		{
			*why = where + "not \"Section<TAB>Key<TAB>whole number\": " + t;
			return false;
		}
		if (SameText("Renderer", f[0]) && SameText("ServerRenderer", f[1]))
		{
			*why = where + "[Renderer] ServerRenderer is in the set (vp64helper on sets it; install.iss refuses it too)";
			return false;
		}
		const Vp64Opt::Id id = Vp64Opt::FindKey(f[1].c_str(), f[1].size());
		if (id >= Vp64Opt::kCount)
		{
			*why = where + "[" + f[0] + "] " + f[1] + ": no such option in this build's options table";
			return false;
		}
		const Vp64Opt::Def& d = Vp64Opt::Definition(id);
		if (!SameText(d.section, f[0]))
		{
			*why = where + "[" + f[0] + "] " + f[1] + ": the option's section is [" + d.section + "]";
			return false;
		}
		if (r.value < d.minValue || r.value > d.maxValue)
		{
			*why = where + "[" + f[0] + "] " + f[1] + " = " + f[2] + ": outside its range " + Num(d.minValue) + " to " +
			       Num(d.maxValue);
			return false;
		}
		for (size_t k = 0; k < rows->size(); ++k)
			if ((*rows)[k].id == (int)id)
			{
				*why = where + "[" + f[0] + "] " + f[1] + " is in the set twice";
				return false;
			}
		r.id = (int)id;
		r.section = d.section;
		r.key = d.key;
		rows->push_back(r);
	}
	if (rows->empty())
	{
		*why = "the set is empty";
		return false;
	}
	return true;
}

int ReadSet(const std::string& dir, std::vector<SetRow>* rows, std::string* path, std::string* why)
{
	rows->clear();
	why->clear();
	*path = dir + "\\" VP64_RELEASE_SET_FILE;
	HANDLE h = U8::CreateFileU8(*path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		const DWORD err = GetLastError();
		if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
		{
			*why = "no such file";
			return 0;
		}
		*why = "cannot be opened (error " + Num((int)err) + ")";
		return -1;
	}
	std::string text(kMaxSetBytes + 1, '\0');
	DWORD got = 0;
	const BOOL ok = ReadFile(h, &text[0], (DWORD)text.size(), &got, NULL);
	CloseHandle(h);
	if (!ok)
	{
		*why = "cannot be read";
		return -1;
	}
	if (got > (DWORD)kMaxSetBytes)
	{
		*why = "larger than 64 KB";
		return -1;
	}
	text.resize(got);
	if (!ParseSet(text.data(), text.size(), rows, why)) return -1;
	return 1;
}

bool TextWithSet(const std::vector<SetRow>& rows, bool serverRendererOn, std::string* text, std::string* why)
{
	why->clear();
	const size_t n = Vp64Opt::DefaultFileText(NULL, 0);
	text->assign(n + 1, '\0');
	Vp64Opt::DefaultFileText(&(*text)[0], n + 1);
	text->resize(n);
	for (size_t i = 0; i < rows.size(); ++i)
		if (!SetLine(*text, Vp64Opt::Definition((Vp64Opt::Id)rows[i].id), rows[i].value, why)) return false;
	if (serverRendererOn && !SetLine(*text, Vp64Opt::Definition(Vp64Opt::kServerRenderer), 1, why)) return false;
	return true;
}

int CreateWithText(const wchar_t* path, const std::string& text, unsigned long* error)
{
	*error = 0;
	HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		const DWORD err = GetLastError();
		if (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS) return 1;
		*error = err;
		return 2;
	}
	DWORD put = 0;
	const BOOL ok = WriteFile(h, text.data(), (DWORD)text.size(), &put, NULL) && put == (DWORD)text.size();
	const DWORD err = ok ? 0 : GetLastError();
	CloseHandle(h);
	if (!ok)
	{
		DeleteFileW(path);  // never a half-written file: the next start tries again
		*error = err ? err : ERROR_WRITE_FAULT;
		return 2;
	}
	return 0;
}

std::string GuardWhy(bool d33, const std::string& sessionWhy, bool writesServerCfg, bool helperMarker, int serverRenderer,
                     bool serverRendererFromFile, const std::string& createNote)
{
	if (!d33 || !writesServerCfg || helperMarker || serverRenderer != 0) return std::string();
	// ticket 0624; a D33 session is a "patch session" in what the player reads (ticket 0859)
	std::string why = "VP64Options.ini gives [Renderer] ServerRenderer = 0 (" +
	                  std::string(serverRendererFromFile ? "set in the file" : "the table's default: the file does not set it") +
	                  ") in a patch session (" + sessionWhy + "): config.ini keeps the game's own fog of war, forests, "
	                  "decals and yield icons off and the server would draw none of them, a degraded world";
	if (!createNote.empty()) why += "; " + createNote;
	return why;
}

std::string CompositeGuardWhy(bool d33, const std::string& sessionWhy, bool writesServerCfg, bool helperMarker,
                              int serverRenderer, const std::string& refused)
{
	if (!d33 || !writesServerCfg || helperMarker || serverRenderer != 1 || refused.empty()) return std::string();
	// ticket 0624
	return "[Renderer] ServerRenderer = 1 in a patch session (" + sessionWhy + "), but the " + refused +
	       ": nothing would put the server's drawing into the game's picture while config.ini keeps the game's fog of war, "
	       "forests, decals and yield icons off, a degraded world (a partial or damaged install)";
}
}  // namespace ProxyOptions

namespace
{
Vp64Opt::Options g_options;  // the values in force in the proxy (defaults until the boot has read the file)
std::string g_createNote;    // ticket 0624: why a missing file was not created in a D33 session ("" otherwise)

void Warn(void* ctx, const char* line) { ProxyRtInt::Log("options: %s: %s", (const char*)ctx, line); }

const char* StatusText(Vp64Opt::LoadStatus st)
{
	switch (st)
	{
	case Vp64Opt::kLoaded: return "read";
	case Vp64Opt::kMissing: return "missing";
	case Vp64Opt::kUnreadable: return "unreadable";
	case Vp64Opt::kTooLarge: return "too large";
	}
	return "?";
}

void LogValues()
{
	for (int i = 0; i < Vp64Opt::kCount; ++i)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
		if (!d.key[0]) continue;   // ticket 4931: a reserved id has no key and no line (as DefaultFileText)
		ProxyRtInt::Log("options: [%s] %s = %d (%s)", d.section, d.key, g_options.value[i],
		                g_options.fromFile[i] ? "from the file" : "default");
	}
	for (int i = 0; i < Vp64Opt::kTextCount; ++i)  // ticket 0680: the text options
	{
		const Vp64Opt::TextDef& d = Vp64Opt::TextDefinition((Vp64Opt::TextId)i);
		if (!d.key[0]) continue;
		ProxyRtInt::Log("options: [%s] %s = \"%s\" (%s)", d.section, d.key, g_options.text[i],
		                g_options.textFromFile[i] ? "from the file" : "default");
	}
}

// Ticket 4931: every extra's effective state and why (docs/extras/flags-and-messages-design.md 1.4). First the three
// switches, then one line per [Extras] row with a key that is no switch (reserved rows skipped; gameplay changes included
// since ticket 0842). The same lines as the server's.
void LogExtras()
{
	char line[512];
	Vp64Opt::DescribeSwitches(g_options, line, sizeof(line));
	ProxyRtInt::Log("options: extras: %s", line);
	int n = 0;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
		if (!d.key[0] || (d.category != Vp64Opt::kCatBugfix && d.category != Vp64Opt::kCatVisual &&
		                  d.category != Vp64Opt::kCatGameplay))
			continue;
		Vp64Opt::DescribeExtra(g_options, (Vp64Opt::Id)i, line, sizeof(line));
		ProxyRtInt::Log("options: extras: %s", line);
		++n;
	}
	if (!n) ProxyRtInt::Log("options: extras: this build has no extra yet (only the three switches)");
}

void LogAll()
{
	LogValues();
	LogExtras();
}
}  // namespace

// ================================================================================================ ticket 5668 (live)
// The one path of a live change (proxy_options.h, the block above LiveOptionsPoll). State: the file's path, the values in
// force with their revision (g_live, g_liveRev: under g_liveCs, read by any thread through LiveOptionsValues), the file's
// stamp of the last read, and what the poll still owes the server (g_livePostDue). The poll runs on one thread (the one
// that calls ICvGame1::Update); LiveOptionsSet may come from another (the menu's Lua runs on the main thread).
namespace
{
CRITICAL_SECTION g_liveCs;
volatile LONG g_liveCsState = 0;   // 0 none, 1 being made, 2 ready
bool g_liveOn = false;             // a file to watch (OptionsBoot found its path)
wchar_t g_livePath[1024];
char g_livePathU8[3 * 1024 + 1];
Vp64Opt::Options g_live;           // the values in force: the newest revision
unsigned g_liveRev = 0;
Vp64Opt::FileStamp g_liveStamp;    // the file as last read (or as before the boot's read)
bool g_liveHaveStamp = false;
volatile LONG g_liveForce = 0;     // LiveOptionsSet was called: look at the next poll
// Ticket 5912: what LiveOptionsSet wrote since the last look; these values are taken as given, not read back from a file
// that somebody else may be writing
unsigned char g_liveAsked[Vp64Opt::kCount], g_liveTextAsked[Vp64Opt::kTextCount];
Vp64Opt::Options g_liveAskedValues;
// Ticket 5912: a changed text that would change a value: it counts when a look at least kLiveCheckMs later finds it again
bool g_livePending = false;
Vp64Opt::FileText g_livePendingText;
unsigned long g_livePendingAt = 0;
// Ticket 5912: the text of g_liveStamp, kept for one more look a second later: a write within the same tick of the file
// system's clock and of the same size leaves the stamp as it was
bool g_liveRecheck = false;
Vp64Opt::FileText g_liveReadText;
unsigned long g_liveReadAt = 0;
// the poll's own (its thread only)
bool g_liveChecked = false;
unsigned long g_liveLastCheck = 0;
bool g_livePostDue = false;        // the revision in force has not reached the server yet
unsigned g_livePostedRev = 0xFFFFFFFFu;
long g_livePostFails = 0;
bool g_liveGoneLogged = false, g_liveBadLogged = false, g_liveBlankLogged = false;
const unsigned long kLiveCheckMs = 1000;   // design 4.1: "looks at the file once a second"
// Ticket 5954: the looks at the file's stamp made by the log's writer thread (LiveOptionsLook), so that a disk that does not
// answer holds no thread of the game. Two slots: the looker fills the one that is not in force, then publishes it by the
// count, so a reader that finds the count unchanged after its copy has a whole one. A look that began before the last
// direct look or the menu's last write (g_lookEpoch) says nothing and is passed over.
struct LiveLook
{
	Vp64Opt::FileStamp stamp;
	bool there;
	LONG epoch;                    // g_lookEpoch when it began
};
LiveLook g_look[2];
volatile LONG g_lookCount = 0;     // looks published; the last one is g_look[count & 1]
volatile LONG g_lookEpoch = 0;
volatile LONG g_lookPath = 0;      // g_livePath may be read without the lock (it does not change while this is 1)
volatile LONG g_lookElsewhere = 0; // the writer thread looks; the poll takes its results
LONG g_lookTaken = 0;              // the poll's own: the count of the last one it took

// The poll's thread: the newest look, once. No wait: when a newer one is published during the copy, the next poll takes it.
bool TakeLook(LiveLook* out)
{
	const LONG n = InterlockedCompareExchange(&g_lookCount, 0, 0);
	if (n == g_lookTaken) return false;
	*out = g_look[n & 1];
	if (InterlockedCompareExchange(&g_lookCount, 0, 0) != n) return false;
	g_lookTaken = n;
	return true;
}
// Ticket 5670: the revision the poll made, for the apply step after the lock (the poll's thread only)
bool g_applyDue = false;
unsigned g_applyRev = 0;
Vp64Opt::Options g_applyBefore, g_applyAfter;

void LiveCsReady()
{
	if (g_liveCsState == 2) return;
	if (InterlockedCompareExchange(&g_liveCsState, 1, 0) == 0)
	{
		InitializeCriticalSection(&g_liveCs);
		InterlockedExchange(&g_liveCsState, 2);
		return;
	}
	while (g_liveCsState != 2) Sleep(0);
}

struct LiveLock
{
	LiveLock()
	{
		LiveCsReady();
		EnterCriticalSection(&g_liveCs);
	}
	~LiveLock() { LeaveCriticalSection(&g_liveCs); }
};

void DropPending()
{
	if (g_livePending) Vp64Opt::FreeText(&g_livePendingText);
	g_livePending = false;
}

void DropRecheck()
{
	if (g_liveRecheck) Vp64Opt::FreeText(&g_liveReadText);
	g_liveRecheck = false;
}

// The file is done with until it changes: st is its stamp of before the read, ft its text (owned from here on).
void LiveReadDone(const Vp64Opt::FileStamp& st, const Vp64Opt::FileText& ft, unsigned long nowMs)
{
	DropPending();
	DropRecheck();
	g_liveStamp = st;
	g_liveHaveStamp = true;
	g_liveReadText = ft;
	g_liveReadAt = nowMs;
	g_liveRecheck = true;
}

bool SameText(const Vp64Opt::FileText& a, const Vp64Opt::FileText& b)
{
	return a.len == b.len && memcmp(a.text, b.text, a.len) == 0;
}

void LiveStop()
{
	LiveLock lock;
	DropPending();
	DropRecheck();
	memset(g_liveAsked, 0, sizeof(g_liveAsked));
	memset(g_liveTextAsked, 0, sizeof(g_liveTextAsked));
	g_liveOn = false;
	InterlockedExchange(&g_lookPath, 0);   // ticket 5954
	InterlockedIncrement(&g_lookEpoch);
	g_liveHaveStamp = false;
	g_liveRev = 0;
	g_liveChecked = false;
	g_livePostDue = false;
	g_livePostedRev = 0xFFFFFFFFu;
	g_livePostFails = 0;
	g_liveGoneLogged = g_liveBadLogged = g_liveBlankLogged = false;
	InterlockedExchange(&g_liveForce, 0);
	g_applyDue = false;    // ticket 5670
	ProxyLive::Restart();  // a new boot sets the features up from its own values
}

// The stamp before the boot's read: a change made between it and the first poll is read by that poll.
void LiveBeforeLoad(const wchar_t* path)
{
	LiveLock lock;
	g_liveHaveStamp = Vp64Opt::StampOf(path, &g_liveStamp);
}

void LiveStart(const wchar_t* path, const char* u8)
{
	LiveLock lock;
	wcsncpy_s(g_livePath, sizeof(g_livePath) / sizeof(g_livePath[0]), path, _TRUNCATE);
	strcpy_s(g_livePathU8, sizeof(g_livePathU8), u8);
	g_live = g_options;
	g_liveRev = 0;
	g_liveOn = true;
	InterlockedExchange(&g_lookPath, 1);   // ticket 5954
	g_livePostDue = true;   // revision 0 goes to the server before the first Update
	ProxyRtInt::Log("options: live: revision 0 = the values above; %s is looked at once a second from the first "
	                "ICvGame1::Update, and only the proxy reads it from now on (ticket 5668)", u8);
}

void LiveWarn(void* ctx, const char* line) { ProxyRtInt::Log("options: live read of %s: %s", (const char*)ctx, line); }

const char* LiveWhen(unsigned char group)
{
	switch (group)
	{
	case Vp64Opt::kLiveAtOnce: return "at once, or from the next AI turn or fight";
	case Vp64Opt::kLiveRedraw: return "after the server redraws part of the world";
	case Vp64Opt::kLiveHandOver: return "after a drawing pass is handed over";
	case Vp64Opt::kLiveNextLoad: return "from the next game started or loaded";
	case Vp64Opt::kLiveNextStart: return "from the next start of the game";
	}
	return "?";
}

// Puts next (n values changed) in force as the next revision; the logs say each change with its group (design 4.3).
void LiveTakeLocked(const Vp64Opt::Options& next, int n)
{
	char line[4096];
	Vp64Opt::DescribeChanges(g_live, next, line, sizeof(line));
	const Vp64Opt::Options before = g_live;
	g_live = next;
	++g_liveRev;
	g_livePostDue = true;
	if (!g_applyDue) g_applyBefore = before;   // ticket 5670: two revisions before one apply: from the older one's before
	g_applyAfter = g_live;
	g_applyRev = g_liveRev;
	g_applyDue = true;
	ProxyRtInt::Log("options: live: revision %u: %d change(s) read from %s: %s (ticket 5668)", g_liveRev, n,
	                g_livePathU8, line);
	for (int i = 0; i < Vp64Opt::kCount; ++i)
		if (before.value[i] != g_live.value[i])
		{
			const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
			ProxyRtInt::Log("options: live: revision %u: [%s] %s = %d takes effect %s (group %s; network game: %s)", g_liveRev,
			                d.section, d.key, g_live.value[i], LiveWhen(d.live), Vp64Opt::LiveGroupLetter(d.live),
			                Vp64Opt::MultiplayerName(d.multiplayer));
		}
	for (int i = 0; i < Vp64Opt::kTextCount; ++i)
		if (strcmp(before.text[i], g_live.text[i]) != 0)
		{
			const Vp64Opt::TextDef& d = Vp64Opt::TextDefinition((Vp64Opt::TextId)i);
			ProxyRtInt::Log("options: live: revision %u: [%s] %s = \"%s\" takes effect %s (group %s; network game: %s)",
			                g_liveRev, d.section, d.key, g_live.text[i], LiveWhen(d.live), Vp64Opt::LiveGroupLetter(d.live),
			                Vp64Opt::MultiplayerName(d.multiplayer));
		}
}

// Ticket 5912: the values LiveOptionsSet wrote since the last look. true: they made a revision.
bool LiveTakeAskedLocked()
{
	Vp64Opt::Options next = g_live;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
		if (g_liveAsked[i])
		{
			next.value[i] = g_liveAskedValues.value[i];
			next.fromFile[i] = 1;
		}
	for (int i = 0; i < Vp64Opt::kTextCount; ++i)
		if (g_liveTextAsked[i])
		{
			memcpy(next.text[i], g_liveAskedValues.text[i], sizeof(next.text[i]));
			next.textFromFile[i] = 1;
		}
	memset(g_liveAsked, 0, sizeof(g_liveAsked));
	memset(g_liveTextAsked, 0, sizeof(g_liveTextAsked));
	const int n = Vp64Opt::CountChanges(g_live, next);
	if (n) LiveTakeLocked(next, n);
	else g_live = next;   // only the from-the-file marks can differ
	return n != 0;
}

// One look: takes what LiveOptionsSet wrote, then reads the file when it changed and makes the next revision when a value in
// force changed. Under the lock. Ticket 5912: a text that would change a value (or keep one, or a from-the-file mark) is held
// (g_livePending) until a look at least kLiveCheckMs later, or one with confirm, finds the same text; an empty file changes
// nothing, however long it stays. Ticket 5954: `given` is a look of the writer thread; NULL: this call looks itself.
void LiveCheckLocked(unsigned long nowMs, bool confirm, const LiveLook* given)
{
	if (given && given->epoch != g_lookEpoch) return;   // older than a direct look or the menu's write
	const bool asked = LiveTakeAskedLocked();
	Vp64Opt::FileStamp st;
	bool there;
	if (given)
	{
		there = given->there;
		st = given->stamp;
	}
	else
	{
		there = Vp64Opt::StampOf(g_livePath, &st);
		InterlockedIncrement(&g_lookEpoch);
	}
	if (!there)
	{
		if (!g_liveGoneLogged)
			ProxyRtInt::Log("options: LOUD: live: %s cannot be found (deleted, moved or no access): the values in force are "
			                "kept (revision %u); it is read again when it is back (ticket 5668)", g_livePathU8, g_liveRev);
		g_liveGoneLogged = true;
		g_liveHaveStamp = false;
		DropPending();
		return;
	}
	g_liveGoneLogged = false;
	const bool sameStamp = g_liveHaveStamp && Vp64Opt::SameStamp(st, g_liveStamp);
	if (sameStamp && (!g_liveRecheck || nowMs - g_liveReadAt < kLiveCheckMs)) return;
	Vp64Opt::FileText ft;
	const Vp64Opt::LoadStatus ls = Vp64Opt::ReadText(g_livePath, &ft);
	if (sameStamp && ls != Vp64Opt::kLoaded) return;   // the one more look: at the next one then
	if (sameStamp && SameText(ft, g_liveReadText))
	{
		Vp64Opt::FreeText(&ft);
		DropPending();
		DropRecheck();
		return;
	}
	if (ls != Vp64Opt::kLoaded)
	{
		DropPending();
		if (!g_liveBadLogged)
			ProxyRtInt::Log("options: LOUD: live: %s changed but %s (error %lu): the values in force are kept (revision %u)%s "
			                "(ticket 5668)", g_livePathU8,
			                ls == Vp64Opt::kTooLarge ? "is larger than an options file may be" : "cannot be read",
			                ft.error, g_liveRev, ls == Vp64Opt::kTooLarge ? "; read again at its next change" : "; tried again");
		g_liveBadLogged = true;
		if (ls == Vp64Opt::kTooLarge)
		{
			g_liveStamp = st;   // not again until it changes
			g_liveHaveStamp = true;
		}
		return;   // unreadable (another program has it open, or it is being written): the next poll tries again
	}
	// st is of before the read: a write after it gives another stamp, so the next look reads again
	g_liveBadLogged = false;
	Vp64Opt::LiveResult* r = (Vp64Opt::LiveResult*)HeapAlloc(GetProcessHeap(), 0, sizeof(Vp64Opt::LiveResult));
	if (!r)
	{
		Vp64Opt::FreeText(&ft);
		return;
	}
	Vp64Opt::LiveCompare(g_live, ft.text, ft.len, r, NULL, NULL);
	if (r->blank)
	{
		if (!g_liveBlankLogged)
			ProxyRtInt::Log("options: LOUD: live: %s is empty (being saved, or emptied by hand): the values in force are kept "
			                "(revision %u); it is read again when something is in it; for the first settings again, close the "
			                "game and delete the file (ticket 5912)", g_livePathU8, g_liveRev);
		g_liveBlankLogged = true;
		LiveReadDone(st, ft, nowMs);
		HeapFree(GetProcessHeap(), 0, r);
		return;
	}
	g_liveBlankLogged = false;
	const bool nothing = !r->nChanged && !r->nKept &&
	                     memcmp(r->next.fromFile, g_live.fromFile, sizeof(g_live.fromFile)) == 0 &&
	                     memcmp(r->next.textFromFile, g_live.textFromFile, sizeof(g_live.textFromFile)) == 0;
	if (!nothing)
	{
		const bool again = g_livePending && SameText(ft, g_livePendingText);
		if (!again || !(confirm || nowMs - g_livePendingAt >= kLiveCheckMs))
		{
			if (again) Vp64Opt::FreeText(&ft);
			else
			{
				DropPending();
				g_livePendingText = ft;   // owned from here on
				g_livePendingAt = nowMs;
				g_livePending = true;
			}
			HeapFree(GetProcessHeap(), 0, r);
			return;
		}
	}
	Vp64Opt::LiveCompare(g_live, ft.text, ft.len, r, LiveWarn, g_livePathU8);   // the same once more, with its warnings
	LiveReadDone(st, ft, nowMs);
	for (int i = 0; i < Vp64Opt::kCount; ++i)
		if (r->kept[i])
		{
			const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
			ProxyRtInt::Log("options: LOUD: live: [%s] %s: the file's value cannot be used: the value in force %d is kept "
			                "(revision %u; the line above says why) (ticket 5668)", d.section, d.key, g_live.value[i], g_liveRev);
		}
	for (int i = 0; i < Vp64Opt::kTextCount; ++i)
		if (r->textKept[i])
		{
			const Vp64Opt::TextDef& d = Vp64Opt::TextDefinition((Vp64Opt::TextId)i);
			ProxyRtInt::Log("options: LOUD: live: [%s] %s: the file's value cannot be used: the value in force \"%s\" is kept "
			                "(revision %u) (ticket 5668)", d.section, d.key, g_live.text[i], g_liveRev);
		}
	if (!r->nChanged)
	{
		g_live = r->next;   // only the from-the-file marks can differ
		if (!asked)
			ProxyRtInt::Log("options: live: %s changed: no value in force changed (revision %u stays) (ticket 5668)",
			                g_livePathU8, g_liveRev);
		HeapFree(GetProcessHeap(), 0, r);
		return;
	}
	LiveTakeLocked(r->next, r->nChanged);
	HeapFree(GetProcessHeap(), 0, r);
}

// Sends the revision in force when the server does not have it yet (the poll's thread).
void LivePost()
{
	static unsigned char buf[Vp64Opt::kLiveMsgMax];
	size_t n = 0;
	unsigned rev = 0;
	{
		LiveLock lock;
		if (!g_livePostDue) return;
		n = Vp64Opt::EncodeLive(g_live, g_liveRev, buf, sizeof(buf));
		rev = g_liveRev;
	}
	if (n > sizeof(buf))
	{
		if (++g_livePostFails <= 3)
			ProxyRtInt::Log("options: LOUD: live: revision %u is %u bytes, more than a message may carry (%u): NOT sent "
			                "(ticket 5668)", rev, (unsigned)n, (unsigned)sizeof(buf));
		return;
	}
	std::string why;
	if (!ProxyRtInt::PostLiveOptions(buf, (unsigned)n, &why))
	{
		const long k = ++g_livePostFails;
		if (k <= 3 || (k % 1000) == 0)
			ProxyRtInt::Log("options: LOUD: live: revision %u could not be sent to the server: %s (%ld failures; sent again "
			                "at the next Update) (ticket 5668)", rev, why.c_str(), k);
		return;
	}
	LiveLock lock;
	if (g_liveRev == rev) g_livePostDue = false;   // a newer revision made meanwhile is still due
	g_livePostedRev = rev;
	ProxyRtInt::Log("options: live: revision %u sent to the server (%u bytes, every option) (ticket 5668)", rev, (unsigned)n);
}
}  // namespace

namespace ProxyRtInt
{
void LiveOptionsPoll() { LiveOptionsPollAt(GetTickCount()); }

void LiveOptionsLook()
{
	if (!g_lookPath) return;
	const LONG n = g_lookCount;   // only this thread changes it
	LiveLook& l = g_look[(n + 1) & 1];
	l.epoch = InterlockedCompareExchange(&g_lookEpoch, 0, 0);
	l.there = Vp64Opt::StampOf(g_livePath, &l.stamp);
	InterlockedExchange(&g_lookCount, n + 1);
}

void LiveOptionsLooksElsewhere(bool on) { InterlockedExchange(&g_lookElsewhere, on ? 1 : 0); }

void LiveOptionsPollAt(unsigned long nowMs)
{
	if (!g_liveOn) return;
	const bool force = InterlockedExchange(&g_liveForce, 0) != 0;
	LiveLook look;
	const bool given = !force && g_lookElsewhere && TakeLook(&look);   // ticket 5954
	if (force || given || (!g_lookElsewhere && (!g_liveChecked || nowMs - g_liveLastCheck >= kLiveCheckMs)))
	{
		g_liveChecked = true;
		g_liveLastCheck = nowMs;
		{
			LiveLock lock;
			LiveCheckLocked(nowMs, false, given ? &look : NULL);
		}
		if (g_applyDue)
		{
			// Ticket 5670: the proxy's apply step, outside the lock (a sink may take a feature's own lock or cross to the
			// DLL); the post below then carries the same revision to the server.
			g_applyDue = false;
			ProxyLiveApply(g_applyBefore, g_applyAfter, g_applyRev);
		}
	}
	if (g_livePostDue) LivePost();
}

bool LiveOptionsSet(const char* key, const char* value, std::string* why)
{
	why->clear();
	LiveLock lock;
	if (!g_liveOn)
	{
		*why = "there is no options file (no path at the boot)";
		Log("options: LOUD: live: %s = %s NOT written: %s (ticket 5668)", key ? key : "", value ? value : "", why->c_str());
		return false;
	}
	// Ticket 5912: one line written into an empty file would become the whole file, every other option at its default
	Vp64Opt::FileText ft;
	if (Vp64Opt::ReadText(g_livePath, &ft) == Vp64Opt::kLoaded)
	{
		bool fromFile = false;
		for (int i = 0; i < Vp64Opt::kCount; ++i) fromFile = fromFile || g_live.fromFile[i];
		for (int i = 0; i < Vp64Opt::kTextCount; ++i) fromFile = fromFile || g_live.textFromFile[i];
		const bool blank = Vp64Opt::BlankText(ft.text, ft.len);
		Vp64Opt::FreeText(&ft);
		if (blank && fromFile)
		{
			// the menu shows this sentence to the player; the next start does write a new file (OptionsBoot)
			*why = "the file is empty. If another program is saving it, try again in a moment. If it stays empty, close the game "
			       "and delete the file: the next start writes a new one";
			Log("options: LOUD: live: %s = %s NOT written to %s: %s; the value in force is kept (revision %u) (ticket 5912)",
			    key ? key : "", value ? value : "", g_livePathU8, why->c_str(), g_liveRev);
			return false;
		}
	}
	char w[400];
	const Vp64Opt::WriteStatus st = Vp64Opt::WriteOption(g_livePath, key, value, w, sizeof(w));
	if (st == Vp64Opt::kWriteDone || st == Vp64Opt::kWriteSame)
	{
		Log("options: live: %s = %s %s %s (revision %u in force; the next look makes the next one) (ticket 5668)", key, value,
		    st == Vp64Opt::kWriteDone ? "written to" : "already given by", g_livePathU8, g_liveRev);
		const Vp64Opt::Id id = Vp64Opt::FindKey(key, strlen(key));   // WriteOption took the key and the value
		const Vp64Opt::TextId tid = Vp64Opt::FindTextKey(key, strlen(key));
		if (id < Vp64Opt::kCount)
		{
			g_liveAsked[id] = 1;
			g_liveAskedValues.value[id] = atoi(value);
		}
		else if (tid < Vp64Opt::kTextCount)
		{
			g_liveTextAsked[tid] = 1;
			strcpy_s(g_liveAskedValues.text[tid], sizeof(g_liveAskedValues.text[tid]), value);
		}
		InterlockedIncrement(&g_lookEpoch);   // ticket 5954: a look under way began before this write
		InterlockedExchange(&g_liveForce, 1);
		return true;
	}
	*why = std::string(Vp64Opt::WriteStatusName(st)) + ": " + w;
	Log("options: LOUD: live: %s = %s NOT written to %s: %s; the value in force is kept (revision %u) (ticket 5668)",
	    key ? key : "", value ? value : "", g_livePathU8, why->c_str(), g_liveRev);
	return false;
}

void LiveOptionsValues(Vp64Opt::Options* out, unsigned* revision)
{
	LiveLock lock;
	*out = g_live;
	*revision = g_liveRev;
}
}  // namespace ProxyRtInt

// ================================================================================================ ticket 5732 (before a load)
// The step before a game is started or loaded (proxy_options.h LiveOptionsBeforeLoad). It runs on the EXE's main thread, the
// poll on the thread of ICvGame1::Update: no Update runs between the end of one game and the first Update of the next, so
// the two never run at the same time.
namespace
{
// The word to the server that a load begins: the newest revision sent once more (srv_options.h SrvLiveOptions::OnMessage: a
// revision it already has = take the options that count from the next load at this load). Nothing is kept due: a word that
// could not be sent is not sent later, because then no load would begin.
bool LoadBeginsPost(char* why, size_t cap)
{
	if (g_livePostDue)
	{
		_snprintf_s(why, cap, _TRUNCATE, "the new values could not be sent to the server (the line above)");
		return false;
	}
	static unsigned char buf[Vp64Opt::kLiveMsgMax];   // the main thread only
	size_t n = 0;
	{
		LiveLock lock;
		n = Vp64Opt::EncodeLive(g_live, g_liveRev, buf, sizeof(buf));
	}
	std::string w;
	if (n <= sizeof(buf) && ProxyRtInt::PostLiveOptions(buf, (unsigned)n, &w)) return true;
	_snprintf_s(why, cap, _TRUNCATE, "the server could not be told that a load begins: %s",
	            n > sizeof(buf) ? "the message is too long" : w.c_str());
	return false;
}
}  // namespace

namespace ProxyRtInt
{
void LiveOptionsBeforeLoad(const char* trigger, Vp64Opt::Options* newest)
{
	*newest = g_options;
	if (!g_liveOn) return;
	Vp64Opt::Options now;
	unsigned rev = 0;
	bool pending = false;
	{
		LiveLock lock;
		InterlockedExchange(&g_liveForce, 0);
		LiveCheckLocked(GetTickCount(), false, NULL);
		pending = g_livePending;
	}
	if (pending) Sleep(kLiveCheckMs);   // ticket 5912: a hand edit no poll has taken: the second look, before this load
	{
		LiveLock lock;
		if (pending) LiveCheckLocked(GetTickCount(), true, NULL);
		if (g_livePending)
			Log("options: LOUD: live: %s is still being written: this load takes the values in force (revision %u) (ticket 5912)",
			    g_livePathU8, g_liveRev);
		now = g_live;
		rev = g_liveRev;
	}
	*newest = now;
	if (rev != 0 && g_livePostDue) LivePost();   // revision 0 (the boot's values) goes with the first Update, as before
	ProxyLiveBeforeLoad(now, rev, LoadBeginsPost, trigger);
}
}  // namespace ProxyRtInt

// Ticket 5734: the read accessor of the VP64 table (proxy_options.h, MenuSource).
namespace
{
std::string g_menuPackDir;  // the x64Dir of the last OptionsBoot
}

namespace ProxyRtInt
{
void OptionsMenuSource(MenuSource* out)
{
	out->packDir = g_menuPackDir;
	{
		LiveLock lock;
		out->file = g_liveOn ? g_livePathU8 : "";
	}
	out->boot = g_options;
	out->set.clear();
	out->setPath.clear();
	out->setWhy = "the boot named no pack folder";
	out->setState = g_menuPackDir.empty() ? 0 : ProxyOptions::ReadSet(g_menuPackDir, &out->set, &out->setPath, &out->setWhy);
	if (out->setState != 1) out->set.clear();
}
}  // namespace ProxyRtInt

namespace ProxyRtInt
{
const Vp64Opt::Options& ProxyOptions() { return g_options; }

std::string OptionsBoot(const std::string& x64Dir, bool d33, const std::string& sessionWhy)
{
	g_options.SetDefaults();
	g_createNote.clear();
	LiveStop();   // ticket 5668: no watch until this boot has a file path
	g_menuPackDir = x64Dir;   // ticket 5734: for OptionsMenuSource
	wchar_t path[1024];
	const Vp64Opt::PathSource src = Vp64Opt::DefaultPath(path, sizeof(path) / sizeof(path[0]));
	if (src == Vp64Opt::kPathNone)
	{
		Log("options: no options file: %s; every option takes its default",
		    GetEnvironmentVariableW(VP64OPT_ENV_VAR, NULL, 0) ? "VP64_OPTIONS is longer than 1023 characters"
		                                                       : "the Documents folder could not be found");
		if (d33) g_createNote = "there is no options file to read (no path)";
		LogAll();
		return std::string();
	}
	char u8[3 * 1024 + 1];
	if (!Vp64Opt::WideToUtf8(path, u8, sizeof(u8)))
	{
		Log("options: the options file's path cannot be converted to UTF-8; every option takes its default");
		if (d33) g_createNote = "the options file's path cannot be converted to UTF-8";
		LogAll();
		return std::string();
	}
	const char* where = src == Vp64Opt::kPathEnv ? "named by VP64_OPTIONS" : "in the Documents folder";
	unsigned long err = 0;
	// Ticket 0624: a D33 session reads the release's option set (needed when the file is missing; named when it lacks keys)
	std::vector<ProxyOptions::SetRow> set;
	std::string setPath, setWhy;
	const int setSt = d33 ? ProxyOptions::ReadSet(x64Dir, &set, &setPath, &setWhy) : 0;
	const bool existed = GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
	if (!d33)
	{
		const Vp64Opt::CreateStatus cs = Vp64Opt::CreateDefaultFile(path, &err);
		if (cs == Vp64Opt::kCreated)
			Log("options: %s (%s) did not exist: created with every option at its default", u8, where);
		else if (cs == Vp64Opt::kCreateFailed)
			Log("options: %s (%s) does not exist and could not be created (error %lu)", u8, where, err);
	}
	else if (!existed && setSt != 1)
	{
		g_createNote = "the file did not exist and the release's option set " + setPath + " " +
		               (setSt == 0 ? std::string("does not exist") : "is not usable: " + setWhy) +
		               ", so the file was not created";
		Log("options: LOUD: %s (%s) does not exist in a D33 session (%s) and the release's option set %s %s: the file is "
		    "NOT created (the table's defaults would give ServerRenderer = 0, a degraded world) (ticket 0624)",
		    u8, where, sessionWhy.c_str(), setPath.c_str(),
		    setSt == 0 ? "does not exist" : ("is not usable: " + setWhy).c_str());
	}
	else if (!existed)
	{
		std::string text, why, names;
		for (size_t i = 0; i < set.size(); ++i)
		{
			char one[96];
			_snprintf_s(one, sizeof(one), _TRUNCATE, "%s%s = %d", i ? ", " : "", set[i].key.c_str(), set[i].value);
			names += one;
		}
		if (!ProxyOptions::TextWithSet(set, true, &text, &why))
		{
			g_createNote = "the file did not exist and its text with the release's option set could not be made: " + why;
			Log("options: LOUD: %s (%s) does not exist in a D33 session: NOT created: %s (ticket 0624)", u8, where, why.c_str());
		}
		else
		{
			const int cs = ProxyOptions::CreateWithText(path, text, &err);
			if (cs == 0)
				Log("options: LOUD: %s (%s) did not exist in a D33 session (%s): re-created with the release's option set %s "
				    "(%s) and ServerRenderer = 1, the other options at their defaults (ticket 0624)",
				    u8, where, sessionWhy.c_str(), setPath.c_str(), names.c_str());
			else if (cs == 2)
			{
				char e[64];
				_snprintf_s(e, sizeof(e), _TRUNCATE, "%lu", err);
				g_createNote = "the file did not exist and could not be created (error " + std::string(e) + ")";
				Log("options: LOUD: %s (%s) does not exist and could not be created with the release's option set (error "
				    "%lu) (ticket 0624)", u8, where, err);
			}
		}
	}
	unsigned warnings = 0;
	LiveBeforeLoad(path);   // ticket 5668: the file's time and size before the read (a change after it is seen)
	const Vp64Opt::LoadStatus st = Vp64Opt::LoadFile(path, g_options, Warn, u8, &warnings);
	Log("options: %s (%s): %s, %u warning%s", u8, where, StatusText(st), warnings, warnings == 1 ? "" : "s");
	if (d33 && existed && setSt == 1)
	{
		// Ticket 0624: an existing file (an older release's after an update, or keys commented out by hand) is never
		// rewritten by the proxy; the set's keys it does not set take the table's defaults, said once here.
		std::string missing;
		int n = 0;
		for (size_t i = 0; i < set.size(); ++i)
		{
			const int id = set[i].id;
			if (g_options.fromFile[id] || g_options.value[id] == set[i].value) continue;
			char one[128];
			_snprintf_s(one, sizeof(one), _TRUNCATE, "%s[%s] %s = %d (the release's %d)", n ? ", " : "",
			            set[i].section.c_str(), set[i].key.c_str(), g_options.value[id], set[i].value);
			missing += one;
			++n;
		}
		if (n)
			Log("options: note: %s does not set %d option(s) of the release's set %s, which take the table's defaults: %s; "
			    "the installer writes them at an update, or delete the file to have it re-created with the set (ticket 0624)",
			    u8, n, setPath.c_str(), missing.c_str());
	}
	else if (d33 && setSt == -1)
		Log("options: the release's option set %s is not usable: %s (ticket 0624)", setPath.c_str(), setWhy.c_str());
	LogAll();
	LiveStart(path, u8);   // ticket 5668
	return u8;
}

std::string OptionsGuard(bool d33, const std::string& sessionWhy, bool writesServerCfg)
{
	const bool marker = GetFileAttributesA("crashlogs\\shell.helper") != INVALID_FILE_ATTRIBUTES;  // proxy_shell.cpp's switch
	const bool fromFile = g_options.fromFile[Vp64Opt::kServerRenderer] != 0;
	const std::string why = ProxyOptions::GuardWhy(d33, sessionWhy, writesServerCfg, marker, g_options.ServerRenderer(),
	                                               fromFile, g_createNote);
	if (why.empty() && d33 && g_options.ServerRenderer() == 0)
		Log("options: LOUD: TEST HOOK: the renderer guard was skipped (ServerRenderer = 0 in a D33 session): %s (ticket "
		    "0624)",
		    !writesServerCfg ? "vpproxy.ini server_config= names the server's config (a test's)"
		                     : "the test switch crashlogs\\shell.helper is present");
	return why;
}

std::string CompositeGuard(bool d33, const std::string& sessionWhy, bool writesServerCfg, const char* refused)
{
	const bool marker = GetFileAttributesA("crashlogs\\shell.helper") != INVALID_FILE_ATTRIBUTES;  // proxy_shell.cpp's switch
	const std::string r = refused ? refused : "";
	const std::string why = ProxyOptions::CompositeGuardWhy(d33, sessionWhy, writesServerCfg, marker,
	                                                        g_options.ServerRenderer(), r);
	if (why.empty() && d33 && g_options.ServerRenderer() == 1 && !r.empty())
		Log("options: LOUD: TEST HOOK: the composite guard was skipped (%s in a D33 session): %s (ticket 0624)", r.c_str(),
		    !writesServerCfg ? "vpproxy.ini server_config= names the server's config (a test's)"
		                     : "the test switch crashlogs\\shell.helper is present");
	return why;
}
}  // namespace ProxyRtInt
