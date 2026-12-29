// proxy_live_apply.cpp - the proxy's apply step of a live options change (ticket 5670, part P). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What and why: proxy_live_apply.h. The sinks are proxy_live_sinks.cpp (the product) or the offline test's.
#include "proxy_live_apply.h"
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

namespace ProxyRtInt
{
void Log(const char* fmt, ...);  // proxy_rt.cpp (declared here, as proxy_options.cpp does: no generated header)
const Vp64Opt::Options& ProxyOptions();  // proxy_options.cpp: the boot's values (ticket 5732)
bool LiveOptionsSet(const char* key, const char* value, std::string* why);  // proxy_options.cpp (ticket 5731)
}

namespace
{
typedef int (*SinkFn)(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);

// One row per option of ProxyLive::kOptions, in its order.
const SinkFn kSinks[ProxyLive::kOptionCount] = {
    ProxyLive::SinkAiUpdateTickMs,   ProxyLive::SinkAiSkipVisualDrain,   ProxyLive::SinkAiDrainUnordered,
    ProxyLive::SinkPlotYieldsOneCrossing, ProxyLive::SinkMaxFrameRate, ProxyLive::SinkModelCaptureStaging,
    ProxyLive::SinkFixSmoothWheel,   ProxyLive::SinkWarSongsOnly,       ProxyLive::SinkExperimentBriefMovement,
    ProxyLive::SinkFixMinimapUnexplored,
    ProxyLive::SinkServerMinimap,    ProxyLive::SinkServerPath,          ProxyLive::SinkServerArc,
    ProxyLive::SinkServerUnits,      ProxyLive::SinkServerCombat,
    ProxyLive::SinkLeaderWarThemeAtWar, ProxyLive::SinkFixMusicKeptSound,
    ProxyLive::SinkEndTurnQuickTick};

// What the proxy's features run with (the apply thread only). g_known false: not taken yet (the first apply takes the
// revision before it, the values the features were set up with).
bool g_known = false;
Vp64Opt::Options g_inForce;          // value[] of the options above: their effective values; text[]: the title prefix
const int kNone = -999;
int g_refusedAt[Vp64Opt::kCount];    // the effective value a feature refused (not tried again until another comes)
int g_heldAt[Vp64Opt::kCount];       // the value held last (one held line per value while the game type stays)
bool g_titleRefused = false;
char g_titleRefusedAt[Vp64Opt::kMaxTextBytes + 1];
bool g_titleHeld = false;
long g_applies = 0, g_applied = 0, g_handed = 0, g_refused = 0, g_held = 0, g_asked = 0;

// Ticket 5732: one row per option of ProxyLive::kLoadOptions, in its order, and the value the running game has (written by
// the step before a load only; -999 = the boot's still: no load has changed it since the boot).
const SinkFn kLoadSinks[ProxyLive::kLoadOptionCount] = {ProxyLive::SinkServerFarmFields};
volatile LONG g_running[ProxyLive::kLoadOptionCount];

void ResetRunning()
{
	for (int k = 0; k < ProxyLive::kLoadOptionCount; ++k) g_running[k] = kNone;
}

int Running(int k)
{
	const LONG v = g_running[k];
	return v != kNone ? (int)v : ProxyLive::EffectiveValue(ProxyRtInt::ProxyOptions(), ProxyLive::kLoadOptions[k]);
}

void ResetState()
{
	ResetRunning();
	g_known = false;
	g_inForce.SetDefaults();
	for (int i = 0; i < Vp64Opt::kCount; ++i) g_refusedAt[i] = g_heldAt[i] = kNone;
	g_titleRefused = g_titleHeld = false;
	g_titleRefusedAt[0] = 0;
	g_applies = g_applied = g_handed = g_refused = g_held = g_asked = 0;
}

struct Init
{
	Init() { ResetState(); }
} g_init;

// Ticket 5731: the live values the server refused in this process (RefusedInProcess). Kept over a new boot of the options.
struct Refusal
{
	int id, value;
	char why[400], report[200];
};
struct Refusals
{
	CRITICAL_SECTION cs;
	Refusal row[4];
	int count;
	Refusals() : count(0) { InitializeCriticalSection(&cs); }
} g_refusals;

// Ticket 5834: g_refusedAt and the value the feature keeps, for a reader on another thread (under g_refusals.cs); g_keptMark
// counts their changes. Ticket 5936: g_heldAt and the refused title too.
struct Kept
{
	int refused, held, running;   // refused, held: kNone = none
};
Kept g_kept[ProxyLive::kOptionCount];
struct KeptTitle
{
	bool refused;
	char at[Vp64Opt::kMaxTextBytes + 1], running[Vp64Opt::kMaxTextBytes + 1];
} g_keptTitle;   // all 0 without a refusal
volatile LONG g_keptMark = 0;

void KeepRefused()
{
	EnterCriticalSection(&g_refusals.cs);
	bool changed = false;
	for (int k = 0; k < ProxyLive::kOptionCount; ++k)
	{
		const Vp64Opt::Id id = ProxyLive::kOptions[k];
		const bool any = g_refusedAt[id] != kNone || g_heldAt[id] != kNone;
		const Kept now = {g_refusedAt[id], g_heldAt[id], any ? g_inForce.value[id] : 0};
		if (memcmp(&now, &g_kept[k], sizeof(now)) == 0) continue;
		g_kept[k] = now;
		changed = true;
	}
	const char* const running = g_inForce.text[Vp64Opt::kWindowTitlePrefix];
	if (g_titleRefused != g_keptTitle.refused ||
	    (g_titleRefused && (strcmp(g_titleRefusedAt, g_keptTitle.at) != 0 || strcmp(running, g_keptTitle.running) != 0)))
	{
		g_keptTitle.refused = g_titleRefused;
		strcpy_s(g_keptTitle.at, sizeof(g_keptTitle.at), g_titleRefused ? g_titleRefusedAt : "");
		strcpy_s(g_keptTitle.running, sizeof(g_keptTitle.running), g_titleRefused ? running : "");
		changed = true;
	}
	LeaveCriticalSection(&g_refusals.cs);
	if (changed) InterlockedIncrement(&g_keptMark);
}

struct KeptInit
{
	KeptInit()
	{
		for (int k = 0; k < ProxyLive::kOptionCount; ++k) g_kept[k].refused = g_kept[k].held = kNone, g_kept[k].running = 0;
	}
} g_keptInit;

// One sentence for the player per ProxyLive::WhyNot, in its order (tools/export/player_texts.py reads them).
const char* const kWhyNot[ProxyLive::kWhyNotCount] = {
    "",
    "The patch could not make this change in the running game.",
    "This option does not change during a network or hot seat game. The next start of the game uses the new value.",
    "The patch's server cannot show its picture in this session, so the game draws everything itself.",
    "The patch cannot read which part of the map is explored, so the game draws the minimap itself.",
    "The patch could not make this work in this session, so the game behaves as it does without this option.",
    "Fetching the yields in one go failed in this session, so each yield is fetched on its own again.",
    "This works only in fights that the patch plays, and in this session the game plays every fight itself.",
    "A part of the patch that plays the fights cannot work on this game, so the game plays every fight itself.",
    "A part of the patch that plays the fights did not start in time, so the game plays every fight itself.",
    "The patch's server did not take over the fights, so the game plays every fight itself.",
    "Fights of the patch did not come to their end, so the game plays every fight itself again.",
    "A part of the patch that plays the fights stopped working, so the game plays every fight itself again.",
    "The patch's server cannot draw this now, so the game draws it. The server takes over by itself as soon as it can.",
};

// The options file's line back to 0. Outside the live lock (ProxyLiveApply runs outside it; LiveOptionsSet takes it and only
// asks the next poll to read the file, so it may be called in the middle of a step).
void SetBack(Vp64Opt::Id id, int refused)
{
	const Vp64Opt::Def& d = Vp64Opt::Definition(id);
	std::string why;
	if (!ProxyRtInt::LiveOptionsSet(d.key, "0", &why))
		ProxyRtInt::Log("options: LOUD: live: [%s] %s could not be set back to 0 in the options file (%s): the file still gives %d, "
		                "and the next start of the game tries it (ticket 5731)", d.section, d.key, why.c_str(), refused);
}

// The network game, asked at most once per apply (only when an option that would be held changed).
struct NetQuestion
{
	int answer;  // -2 = not asked yet
	NetQuestion() : answer(-2) {}
	int Ask()
	{
		if (answer == -2)
		{
			answer = ProxyLive::NetworkGame();
			++g_asked;
		}
		return answer;
	}
};

const char* HeldWhy(int net)
{
	return net > 0 ? "a network or hot seat game runs"
	               : "the game type could not be asked of the DLL (counted as a network game, the safe side)";
}

void Clause(char* text, size_t cap, const char* fallback)
{
	if (!text[0]) _snprintf_s(text, cap, _TRUNCATE, "%s", fallback);
}

// The text after the value for an extra whose effective value is not its own line: why (its switch, the extra it needs).
void ExtraNote(const Vp64Opt::Options& o, Vp64Opt::Id id, char* out, size_t cap)
{
	out[0] = 0;
	const Vp64Opt::Def& d = Vp64Opt::Definition(id);
	if (d.category == Vp64Opt::kCatNone) return;
	if (ProxyLive::EffectiveValue(o, id) == o.value[id]) return;
	char line[300];
	Vp64Opt::DescribeExtra(o, id, line, sizeof(line));
	_snprintf_s(out, cap, _TRUNCATE, " (in effect %d: %s)", ProxyLive::EffectiveValue(o, id), line);
}

void ApplyWhole(int k, const Vp64Opt::Options& after, unsigned revision, NetQuestion& net)
{
	const Vp64Opt::Id id = ProxyLive::kOptions[k];
	const Vp64Opt::Def& d = Vp64Opt::Definition(id);
	const int want = ProxyLive::EffectiveValue(after, id);
	const int had = g_inForce.value[id];
	if (want == had)
	{
		g_refusedAt[id] = g_heldAt[id] = kNone;
		return;
	}
	if (want == g_refusedAt[id]) return;  // refused before: not again until the file gives another value
	char note[400];
	ExtraNote(after, id, note, sizeof(note));
	if (ProxyLive::HeldInNetworkGame(d.multiplayer))
	{
		const int n = net.Ask();
		if (n != 0)
		{
			if (g_heldAt[id] != want)
			{
				g_heldAt[id] = want;
				++g_held;
				ProxyRtInt::Log("options: LOUD: live: [%s] %s = %d held: %s (network game: %s; the options lock of tickets 5669 "
				                "and 5434 is not built yet): the feature keeps %d until the next start of the game or a later "
				                "change made outside such a game (revision %u)%s (ticket 5670)",
				                d.section, d.key, want, HeldWhy(n), Vp64Opt::MultiplayerName(d.multiplayer), had, revision,
				                note);
			}
			return;
		}
	}
	g_heldAt[id] = kNone;
	// inForce for the sink: every value the features run with, this option's new one included
	g_inForce.value[id] = want;
	char text[600];
	text[0] = 0;
	int refused = 0, r = ProxyLive::kRefused;
	std::string refusedWhy;   // ticket 5731: the server refused this value before: the same answer, and no sink is asked
	const bool again = ProxyLive::RefusedInProcess(id, &refused, &refusedWhy, NULL) && refused == want;
	if (again)
		_snprintf_s(text, sizeof(text), _TRUNCATE, "%s (refused earlier in this session)", refusedWhy.c_str());
	else
		r = kSinks[k](want, g_inForce, text, sizeof(text));
	if (r == ProxyLive::kApplied || r == ProxyLive::kHanded)
	{
		g_refusedAt[id] = kNone;
		if (r == ProxyLive::kApplied)
		{
			++g_applied;
			Clause(text, sizeof(text), "the feature runs with it");
			ProxyRtInt::Log("options: live: [%s] %s = %d applied: %s (revision %u)%s (ticket 5670)", d.section, d.key, want, text,
			                revision, note);
		}
		else
		{
			++g_handed;
			Clause(text, sizeof(text), "to the feature's thread");
			ProxyRtInt::Log("options: live: [%s] %s = %d handed over: %s (revision %u)%s (ticket 5670)", d.section, d.key, want,
			                text, revision, note);
		}
		return;
	}
	g_inForce.value[id] = had;
	g_refusedAt[id] = want;
	++g_refused;
	Clause(text, sizeof(text), "the feature refused it");
	ProxyRtInt::Log("options: LOUD: live: [%s] %s = %d NOT applied: %s; the feature keeps %d until the next start of the "
	                "game (revision %u)%s (ticket 5670)",
	                d.section, d.key, want, text, had, revision, note);
	if (again) SetBack(id, want);
}

void ApplyTitle(const Vp64Opt::Options& after, unsigned revision, NetQuestion& net)
{
	const Vp64Opt::TextDef& d = Vp64Opt::TextDefinition(Vp64Opt::kWindowTitlePrefix);
	const char* want = after.text[Vp64Opt::kWindowTitlePrefix];
	char* had = g_inForce.text[Vp64Opt::kWindowTitlePrefix];
	if (strcmp(want, had) == 0)
	{
		g_titleRefused = g_titleHeld = false;
		return;
	}
	if (g_titleRefused && strcmp(want, g_titleRefusedAt) == 0) return;
	if (ProxyLive::HeldInNetworkGame(d.multiplayer) && net.Ask() != 0)
	{
		// picture only today; kept for a later sorting (5434)
		if (!g_titleHeld) ++g_held;
		g_titleHeld = true;
		ProxyRtInt::Log("options: LOUD: live: [%s] %s = \"%s\" held: %s; the title keeps \"%s\" (revision %u) (ticket 5670)",
		                d.section, d.key, want, HeldWhy(net.answer), had, revision);
		return;
	}
	g_titleHeld = false;
	char text[600];
	text[0] = 0;
	const int r = ProxyLive::SinkWindowTitlePrefix(want, text, sizeof(text));
	if (r == ProxyLive::kApplied || r == ProxyLive::kHanded)
	{
		g_titleRefused = false;
		strcpy_s(had, Vp64Opt::kMaxTextBytes + 1, want);
		if (r == ProxyLive::kApplied) ++g_applied; else ++g_handed;
		Clause(text, sizeof(text), "the title keeper runs with it");
		ProxyRtInt::Log("options: live: [%s] %s = \"%s\" %s: %s (revision %u) (ticket 5670)", d.section, d.key, want,
		                r == ProxyLive::kApplied ? "applied" : "handed over", text, revision);
		return;
	}
	g_titleRefused = true;
	strcpy_s(g_titleRefusedAt, sizeof(g_titleRefusedAt), want);
	++g_refused;
	Clause(text, sizeof(text), "the title keeper refused it");
	ProxyRtInt::Log("options: LOUD: live: [%s] %s = \"%s\" NOT applied: %s; the title keeps \"%s\" until the next start of "
	                "the game (revision %u) (ticket 5670)",
	                d.section, d.key, want, text, had, revision);
}
}  // namespace

namespace ProxyLive
{
int EffectiveValue(const Vp64Opt::Options& o, Vp64Opt::Id id)
{
	const Vp64Opt::Def& d = Vp64Opt::Definition(id);
	if (d.category == Vp64Opt::kCatNone || d.category == Vp64Opt::kCatSwitch) return o.value[id];
	return Vp64Opt::Extra(o, id).value;
}

bool HeldInNetworkGame(unsigned char multiplayer) { return multiplayer != Vp64Opt::kMpPictureOnly; }

void Restart()
{
	g_known = false;
	for (int i = 0; i < Vp64Opt::kCount; ++i) g_refusedAt[i] = g_heldAt[i] = kNone;
	g_titleRefused = g_titleHeld = false;
	ResetRunning();   // ticket 5732
	KeepRefused();    // ticket 5834
}

bool RunningGameValue(Vp64Opt::Id id, int* running)
{
	for (int k = 0; k < kLoadOptionCount; ++k)
		if (kLoadOptions[k] == id)
		{
			if (running) *running = Running(k);
			return true;
		}
	return false;
}

bool RefusedInProcess(Vp64Opt::Id id, int* value, std::string* why, std::string* report)
{
	bool found = false;
	EnterCriticalSection(&g_refusals.cs);
	for (int i = 0; i < g_refusals.count && !found; ++i)
	{
		const Refusal& r = g_refusals.row[i];
		if (r.id != (int)id) continue;
		found = true;
		if (value) *value = r.value;
		if (why) *why = r.why;
		if (report) *report = r.report;
	}
	LeaveCriticalSection(&g_refusals.cs);
	return found;
}

bool NotInEffect(Vp64Opt::Id id, const Vp64Opt::Options& now, Ineffect* out)
{
	if (id < 0 || id >= Vp64Opt::kCount) return false;
	const int want = EffectiveValue(now, id);
	int refused = 0;
	if (RefusedInProcess(id, &refused, NULL, NULL) && refused == want) return false;
	Kept kept = {kNone, kNone, 0};
	EnterCriticalSection(&g_refusals.cs);
	for (int k = 0; k < kOptionCount; ++k)
		if (kOptions[k] == id) kept = g_kept[k];
	LeaveCriticalSection(&g_refusals.cs);
	WhyNot why = kInEffect;
	out->running = 0;
	out->ends = kEndsAtStart;
	if (kept.refused == want)
	{
		why = kWhyNotTakenLive;
		out->running = kept.running;
	}
	else if (kept.held == want)
	{
		why = kWhyHeld;
		out->running = kept.running;
		out->ends = kEndsItself;   // also at the next change of an option made outside such a game
	}
	else if (want != 0)
	{
		for (size_t i = 0; i < sizeof(kGivenUpOptions) / sizeof(kGivenUpOptions[0]); ++i)
			if (kGivenUpOptions[i] == id) why = GivenUpNow(id);
		if (why == kWhyOverlay) out->ends = kEndsItself;
		// Switched off in the file itself: the next start would not bring it either, so "until the next start" would be wrong
		if ((why == kWhyNoPicture && now.ServerRenderer() == 0) || (why == kWhyFightOption && now.ServerCombat() == 0))
			why = kInEffect;
	}
	out->why = kWhyNot[why];
	return why != kInEffect;
}

bool TextNotInEffect(Vp64Opt::TextId id, const Vp64Opt::Options& now, char* running, size_t cap, Ineffect* out)
{
	if (id != Vp64Opt::kWindowTitlePrefix) return false;
	EnterCriticalSection(&g_refusals.cs);
	const bool refused = g_keptTitle.refused && strcmp(g_keptTitle.at, now.text[id]) == 0;
	if (refused) _snprintf_s(running, cap, _TRUNCATE, "%s", g_keptTitle.running);
	LeaveCriticalSection(&g_refusals.cs);
	if (!refused) return false;
	out->running = 0;
	out->ends = kEndsAtStart;
	out->why = kWhyNot[kWhyNotTakenLive];
	return true;
}

unsigned NotInEffectMark()
{
	unsigned mark = (unsigned)g_keptMark;
	for (size_t i = 0; i < sizeof(kGivenUpOptions) / sizeof(kGivenUpOptions[0]); ++i)
		mark = (mark ^ (unsigned)GivenUpNow(kGivenUpOptions[i])) * 16777619u;   // odd: no answer is shifted out of the 32 bits
	return mark;
}

void Refuse(Vp64Opt::Id id, int value, const std::string& why, const std::string& report)
{
	EnterCriticalSection(&g_refusals.cs);
	int i = 0;
	while (i < g_refusals.count && g_refusals.row[i].id != (int)id) ++i;
	if (i < (int)(sizeof(g_refusals.row) / sizeof(g_refusals.row[0])))
	{
		Refusal& r = g_refusals.row[i];
		r.id = (int)id;
		r.value = value;
		_snprintf_s(r.why, sizeof(r.why), _TRUNCATE, "%s", why.c_str());
		_snprintf_s(r.report, sizeof(r.report), _TRUNCATE, "%s", report.c_str());
		if (i == g_refusals.count) ++g_refusals.count;
	}
	LeaveCriticalSection(&g_refusals.cs);
	const Vp64Opt::Def& d = Vp64Opt::Definition(id);
	ProxyRtInt::Log("options: LOUD: live: [%s] %s = %d was REFUSED by the server: %s; the game goes on as before, and it can be "
	                "switched on again at the next start of the game (report: %s) (ticket 5731)",
	                d.section, d.key, value, why.c_str(), report.empty() ? "none" : report.c_str());
	SetBack(id, value);   // after the entry: the menu asks for it when it sees the revision this makes
}

bool ParseRefused(const std::string& text, unsigned long serverPid, Vp64Opt::Id* id, int* value, std::string* why,
                  std::string* detail)
{
	std::string pid, key, val, w, det;
	for (size_t at = 0; at < text.size();)
	{
		size_t end = text.find('\n', at);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(at, end - at);
		at = end + 1;
		if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
		const size_t eq = line.find('=');
		if (eq == std::string::npos) continue;
		const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
		if (k == "pid") pid = v;
		else if (k == "key") key = v;
		else if (k == "value") val = v;
		else if (k == "why") w = v;
		else if (k == "detail") det = v;
	}
	if (pid.empty() || strtoul(pid.c_str(), NULL, 10) != serverPid || val.empty() || w.empty()) return false;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
		if (key == Vp64Opt::Definition((Vp64Opt::Id)i).key)
		{
			*id = (Vp64Opt::Id)i;
			*value = atoi(val.c_str());
			*why = w;
			*detail = det;
			return true;
		}
	return false;
}

namespace Test
{
void Reset()
{
	ResetState();
	g_refusals.count = 0;   // ticket 5731
	KeepRefused();          // ticket 5834
}
long Applies() { return g_applies; }
long Applied() { return g_applied; }
long Handed() { return g_handed; }
long Refused() { return g_refused; }
long Held() { return g_held; }
long NetworkAsked() { return g_asked; }
int InForce(Vp64Opt::Id id) { return g_known && id >= 0 && id < Vp64Opt::kCount ? g_inForce.value[id] : kNone; }
const char* TitleInForce() { return g_known ? g_inForce.text[Vp64Opt::kWindowTitlePrefix] : ""; }
}  // namespace Test
}  // namespace ProxyLive

void ProxyLiveApply(const Vp64Opt::Options& before, const Vp64Opt::Options& after, unsigned revision)
{
	if (!g_known)
	{
		// The first revision after the boot: the features run with the values of the revision before it.
		g_inForce = before;
		for (int k = 0; k < ProxyLive::kOptionCount; ++k)
			g_inForce.value[ProxyLive::kOptions[k]] = ProxyLive::EffectiveValue(before, ProxyLive::kOptions[k]);
		g_known = true;
	}
	bool any = strcmp(after.text[Vp64Opt::kWindowTitlePrefix], g_inForce.text[Vp64Opt::kWindowTitlePrefix]) != 0;
	if (!any) g_titleRefused = g_titleHeld = false;
	for (int k = 0; k < ProxyLive::kOptionCount; ++k)
	{
		const Vp64Opt::Id id = ProxyLive::kOptions[k];
		if (ProxyLive::EffectiveValue(after, id) != g_inForce.value[id])
			any = true;
		else
			g_refusedAt[id] = g_heldAt[id] = kNone;   // the file gives the value in force again: a later change is tried anew
	}
	KeepRefused();      // ticket 5834: a refused value that the file gave up
	if (!any) return;   // only options of other parts (the server's, group B, C, D, E) changed
	++g_applies;
	NetQuestion net;
	for (int k = 0; k < ProxyLive::kOptionCount; ++k) ApplyWhole(k, after, revision, net);
	ApplyTitle(after, revision, net);
	KeepRefused();      // ticket 5834: a value refused now (5936: or held)
}

int ProxyLiveBeforeLoad(const Vp64Opt::Options& now, unsigned revision, ProxyLiveLoadPost post, const char* trigger)
{
	int want[ProxyLive::kLoadOptionCount], had[ProxyLive::kLoadOptionCount];
	int n = 0;
	for (int k = 0; k < ProxyLive::kLoadOptionCount; ++k)
	{
		want[k] = ProxyLive::EffectiveValue(now, ProxyLive::kLoadOptions[k]);
		had[k] = Running(k);
		if (want[k] != had[k]) ++n;
	}
	if (!n) return 0;
	// the EXE's side first: the server's follows only when every sink took its value
	char text[ProxyLive::kLoadOptionCount][600];
	char why[700];
	why[0] = 0;
	int done = 0;   // rows whose sink has the new value: those below it
	bool ok = true;
	for (; done < ProxyLive::kLoadOptionCount && ok; ++done)
	{
		const int k = done;
		text[k][0] = 0;
		if (want[k] == had[k]) continue;
		if (kLoadSinks[k](want[k], now, text[k], sizeof(text[k])) != ProxyLive::kRefused) continue;
		Clause(text[k], sizeof(text[k]), "the feature refused it");
		const Vp64Opt::Def& d = Vp64Opt::Definition(ProxyLive::kLoadOptions[k]);
		_snprintf_s(why, sizeof(why), _TRUNCATE, "[%s] %s: %s", d.section, d.key, text[k]);
		ok = false;
		break;
	}
	if (ok && !post(why, sizeof(why)))
	{
		ok = false;
		if (!why[0]) _snprintf_s(why, sizeof(why), _TRUNCATE, "the server could not be told");
	}
	for (int k = 0; k < ProxyLive::kLoadOptionCount; ++k)
	{
		if (want[k] == had[k]) continue;
		const Vp64Opt::Def& d = Vp64Opt::Definition(ProxyLive::kLoadOptions[k]);
		if (ok)
		{
			InterlockedExchange(&g_running[k], want[k]);
			Clause(text[k], sizeof(text[k]), "the feature runs with it");
			ProxyRtInt::Log("options: live: [%s] %s = %d acts from this load on (%s; the game before had %d): %s (revision %u) "
			                "(ticket 5732)", d.section, d.key, want[k], trigger, had[k], text[k], revision);
			continue;
		}
		char back[600];
		back[0] = 0;
		const bool putBack = k >= done || kLoadSinks[k](had[k], now, back, sizeof(back)) != ProxyLive::kRefused;
		ProxyRtInt::Log("options: LOUD: live: [%s] %s = %d NOT taken at this load (%s): %s; the game and the server both keep %d, "
		                "and the next load tries again%s%s (revision %u) (ticket 5732)",
		                d.section, d.key, want[k], trigger, why, had[k],
		                putBack ? "" : "; but the game's side could NOT be put back: ", putBack ? "" : back, revision);
	}
	return ok ? n : 0;
}
