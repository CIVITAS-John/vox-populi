// srv_options.cpp - the server reads the patch's options file (one-off 9042, decisions D89 and D88). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
// See srv_options.h. The loader itself is options/src/vp64_options.cpp, the same code the proxy uses.
#include "srv_options.h"
#include "srv_common.h"
#include "vp64_ini_writer.h"  // ticket 5668: the live message (DecodeLive, EncodeLive, DescribeChanges)
#include "srv_live_apply.h"   // ticket 5670: the DLL thread's apply step
#include "render/srv_live_handover.h"   // ticket 5732: LiveNextLoadSlot (the options only, no renderer header)
#include <stdlib.h>
#include <string>

namespace
{
Vp64Opt::Options s_options;

void Warn(void* ctx, const char* line) { SrvLog("options: %s: %s", (const char*)ctx, line); }

const char* StatusText(Vp64Opt::LoadStatus st)
{
	switch (st)
	{
	case Vp64Opt::kLoaded: return "read";
	case Vp64Opt::kMissing: return "missing (every option takes its default)";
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
		SrvLog("options: [%s] %s = %d (%s)", d.section, d.key, s_options.value[i],
		       s_options.fromFile[i] ? "from the file" : "default");
	}
}

// Ticket 4931: every extra's effective state and why (docs/extras/flags-and-messages-design.md 1.4). First the three
// switches, then one line per [Extras] row with a key that is no switch (reserved rows skipped; gameplay changes included
// since ticket 0842).
void LogExtras()
{
	char line[512];
	Vp64Opt::DescribeSwitches(s_options, line, sizeof(line));
	SrvLog("options: extras: %s", line);
	int n = 0;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
		if (!d.key[0] || (d.category != Vp64Opt::kCatBugfix && d.category != Vp64Opt::kCatVisual &&
		                  d.category != Vp64Opt::kCatGameplay))
			continue;
		Vp64Opt::DescribeExtra(s_options, (Vp64Opt::Id)i, line, sizeof(line));
		SrvLog("options: extras: %s", line);
		++n;
	}
	if (!n) SrvLog("options: extras: this build has no extra yet (only the three switches)");
}

void LogAll()
{
	LogValues();
	LogExtras();
}
}  // namespace

const Vp64Opt::Options& SrvOptions() { return s_options; }

// Ticket 5146: [Extras] RoadConnectionAnyOwner in effect (EnableVisualAdditions = 1 and its own line 1), for the feed's
// layout capture (server/src/remote/srv_remote_feed.cpp declares it, so that its unit test defines its own). Read on the
// DLL's thread at every GameplayPlotStateChange: the start's value, until a live change sets another (ticket 5670,
// SrvSetRoadConnectionAnyOwner from srv_live_apply_dll.cpp on the same thread).
namespace
{
volatile LONG s_roadAnyOwner = -1;   // -1 not taken yet, 0 off, 1 on
}
bool SrvRoadConnectionAnyOwner()
{
	LONG v = s_roadAnyOwner;
	if (v < 0)
	{
		v = Vp64Opt::Extra(s_options, Vp64Opt::kRoadConnectionAnyOwner).on ? 1 : 0;
		InterlockedCompareExchange(&s_roadAnyOwner, v, -1);
		v = s_roadAnyOwner;
	}
	return v == 1;
}
void SrvSetRoadConnectionAnyOwner(bool on) { InterlockedExchange(&s_roadAnyOwner, on ? 1 : 0); }

void SrvOptionsLoad()
{
	s_options.SetDefaults();
	const std::string path = SrvCfgStr("options_file");
	if (path.empty())
	{
		SrvLog("options: server.cfg names no options_file: every option takes its default");
		LogAll();
		return;
	}
	wchar_t wpath[1024];
	if (!Vp64Opt::Utf8ToWide(path.c_str(), wpath, sizeof(wpath) / sizeof(wpath[0])))
	{
		SrvLog("options: options_file %s is not valid UTF-8 or longer than 1023 characters: every option takes its "
		       "default", path.c_str());
		LogAll();
		return;
	}
	unsigned warnings = 0;
	const Vp64Opt::LoadStatus st = Vp64Opt::LoadFile(wpath, s_options, Warn, (void*)path.c_str(), &warnings);
	SrvLog("options: %s: %s, %u warning%s", path.c_str(), StatusText(st), warnings, warnings == 1 ? "" : "s");
	LogAll();
}

// ================================================================================================ ticket 5668 (live)
// srv_options.h, SrvLiveOptions. The newest revision received (s_rx, under s_live.cs) and the DLL's values in force (read
// and written only on the DLL's thread); s_dllDue: a revision waits for it. The render half: render/srv_render_options.cpp.
namespace
{
struct LiveCs
{
	CRITICAL_SECTION cs;
	LiveCs() { InitializeCriticalSection(&cs); }
	~LiveCs() { DeleteCriticalSection(&cs); }
};
LiveCs s_live;
// Ticket 5732: one message at a time, from the look at the newest revision to its offer to both sides: posts come on two
// channels (the EXE's main thread's before a load, the Update's thread's in play), each served by its own thread. Taken
// before s_live.cs and the locks of SrvLog, RenderOffer and LiveNextLoad, never while one of them is held; nothing is
// waited for while it is held, and the DLL is never called.
LiveCs s_order;
struct OrderHold
{
	OrderHold() { EnterCriticalSection(&s_order.cs); }
	~OrderHold() { LeaveCriticalSection(&s_order.cs); }
};
Vp64Opt::Options s_rx;           // the newest revision received
int s_rxRev = -1;                // its number (-1: none yet)
volatile LONG s_dllDue = 0;
long s_refused = 0, s_stale = 0;
// the DLL's thread
Vp64Opt::Options s_dll;
int s_dllRev = -1;
bool s_dllInit = false;
// ticket 5670: the network hold (NoteNetworkGame, OnMessage)
volatile LONG s_network = -1;    // -1 not asked yet, 0 no network game, 1 a network game runs
ULONGLONG s_netAskedTick = 0;    // the DLL's thread
Vp64Opt::Options s_rxWanted;     // the newest revision as received, before the hold (under s_live.cs)
bool s_heldAny = false;          // s_rx holds back values of s_rxWanted (under s_live.cs)
// the test hook (direct mode)
bool s_hookParsed = false, s_hookFired = false;
int s_hookTurn = 0;
std::string s_hookSpec;

void LiveWarn(void* ctx, const char* line) { SrvLog("options: LOUD: live: %s: %s (ticket 5668)", (const char*)ctx, line); }

// Takes the waiting revision into *side (under the lock); the line names what changed against the side's values.
bool TakeRevision(volatile LONG* due, Vp64Opt::Options* side, int* sideRev, char* line, size_t cap, int* rev)
{
	if (InterlockedExchange(due, 0) == 0) return false;
	EnterCriticalSection(&s_live.cs);
	const Vp64Opt::Options next = s_rx;
	*rev = s_rxRev;
	LeaveCriticalSection(&s_live.cs);
	Vp64Opt::DescribeChanges(*side, next, line, cap);
	*side = next;
	*sideRev = *rev;
	return true;
}
}  // namespace

namespace SrvLiveOptions
{
void OnMessage(const unsigned char* p, size_t n, const char* via)
{
	Vp64Opt::Options* dec = new Vp64Opt::Options();
	char why[200];
	unsigned rev = 0, warnings = 0;
	OrderHold order;   // ticket 5732
	EnterCriticalSection(&s_live.cs);
	const Vp64Opt::Options base = s_rxRev >= 0 ? s_rx : s_options;
	const int last = s_rxRev;
	LeaveCriticalSection(&s_live.cs);
	if (!Vp64Opt::DecodeLive(p, n, base, dec, &rev, LiveWarn, (void*)via, &warnings, why, sizeof(why)))
	{
		const long k = InterlockedIncrement(&s_refused);
		if (k <= 5) SrvLog("options: LOUD: live: a message from %s (%zu bytes) is refused: %s (ticket 5668)", via, n, why);
		delete dec;
		return;
	}
	// ticket 5732: the newest revision once more is the proxy's word that a game is about to be started or loaded: the
	// options that count from the next load are taken at its field, with the values in force here (a hold included)
	if (rev != 0 && last >= 0 && rev == (unsigned)last)
	{
		SrvLog("options: live: revision %u again from %s: a game is about to be started or loaded; the options that count from "
		       "the next load are taken with its map (ticket 5732)", rev, via);
		srvrender::LiveNextLoadSlot().loadBegins(base, last);
		delete dec;
		return;
	}
	// revision 0 is a proxy's boot: always taken (a second boot of the proxy in one session starts its count again)
	if (rev > 0x7FFFFFFFu || (rev != 0 && last >= 0 && (int)rev <= last))
	{
		const long k = InterlockedIncrement(&s_stale);
		if (k <= 5)
			SrvLog("options: live: revision %u from %s is not newer than revision %d: ignored (ticket 5668)", rev, via, last);
		delete dec;
		return;
	}
	static char line[8192];   // under s_order (ticket 5732), as `held` below
	// ticket 5670: the network hold. Revision 0 with the game type not asked yet counts as no network game (it equals the
	// start read anyway); any other with it not known is held (the safe side).
	const LONG net = s_network;
	const Vp64Opt::Options wanted = *dec;
	int nHeld = 0;
	if (net == 1 || (net < 0 && rev != 0))
	{
		static char held[4096];
		nHeld = SrvLiveApply::HoldNetworkChanges(base, dec, held, sizeof(held));
		if (nHeld)
			SrvLog("options: LOUD: live: revision %u from %s: %d option(s) held while a network game runs%s: from the next "
			       "start (or as soon as no network game runs): %s (ticket 5670)", rev, via, nHeld,
			       net < 0 ? " (or the game type is not known yet)" : "", held);
	}
	Vp64Opt::DescribeChanges(base, *dec, line, sizeof(line));
	const int nChanged = Vp64Opt::CountChanges(base, *dec);
	if (rev == 0)
	{
		if (!nChanged)
			SrvLog("options: live: revision 0 (the values %s read at its start) equals the server's start read (ticket 5668)",
			       via);
		else
			SrvLog("options: LOUD: live: revision 0 (the values %s read at its start) differs from the server's start read "
			       "in %d value(s), the file changed between the two reads: %s's are taken: %s (ticket 5668)", via,
			       nChanged, via, line);
	}
	else
		SrvLog("options: live: revision %u received from %s (%zu bytes): %s; the DLL's thread takes it at its next safe "
		       "point, the renderer at its next frame (ticket 5668)", rev, via, n, line);
	EnterCriticalSection(&s_live.cs);
	s_rx = *dec;
	s_rxRev = (int)rev;
	s_rxWanted = wanted;
	s_heldAny = nHeld > 0;
	LeaveCriticalSection(&s_live.cs);
	RenderOffer(*dec, (int)rev);
	delete dec;
	InterlockedExchange(&s_dllDue, 1);
}

bool DllDue() { return s_dllDue != 0 || SrvLiveApplyPending(); }

bool NetworkGame() { return s_network == 1; }

void NoteNetworkGame(ICvGameContext1* ctx)
{
	const ULONGLONG now = GetTickCount64();
	if (s_network >= 0 && !s_dllDue && now - s_netAskedTick < 1000)
		return;
	s_netAskedTick = now;
	LONG v = -1;
	if (ctx)
		if (ICvPreGame1* p = ctx->GetPreGame())
		{
			v = p->isNetworkMultiplayerGame() ? 1 : 0;
			p->Destroy();
		}
	if (v < 0)
		return;   // not known: the value before stays
	const LONG before = InterlockedExchange(&s_network, v);
	RenderSetNetworkGame(v != 0);   // ticket 5819
	if (before != v)
		SrvLog("options: live: %s (the DLL's game type; ticket 5670)",
		       v ? "a network game runs: a change of an option that is not picture-only is held until it ends"
		         : "no network game runs: every live change takes effect");
	if (v != 0)
		return;
	// the network game has ended: the held values take effect as a revision of their own (same number)
	OrderHold order;   // ticket 5732: no newer revision is offered between the look and the offer
	EnterCriticalSection(&s_live.cs);
	const bool held = s_heldAny;
	Vp64Opt::Options o;
	int rev = s_rxRev;
	if (held)
	{
		o = s_rxWanted;
		s_rx = s_rxWanted;
		s_heldAny = false;
	}
	LeaveCriticalSection(&s_live.cs);
	if (!held)
		return;
	SrvLog("options: live: revision %d: the options held while a network game ran take effect now (no network game runs); "
	       "the DLL's thread takes them at this safe point, the renderer at its next frame (ticket 5670)", rev);
	RenderOffer(o, rev);
	InterlockedExchange(&s_dllDue, 1);
}

void AtDllSafePoint(int turn, ICvGameContext1* ctx)
{
	if (!s_dllInit)
	{
		s_dll = s_options;
		s_dllInit = true;
	}
	if (!s_dllDue)
	{
		if (SrvLiveApplyPending())   // ticket 5670: a held or retried consumer waits
			SrvLiveApplyDll(s_dll, s_dll, s_dllRev, turn, ctx);
		return;
	}
	static char line[8192];   // the DLL's thread only
	int rev = -1;
	const Vp64Opt::Options before = s_dll;
	if (!TakeRevision(&s_dllDue, &s_dll, &s_dllRev, line, sizeof(line), &rev)) return;
	SrvLog("options: live: revision %d in force on the DLL's thread from turn %d (the safe point before ICvGame1::Update): "
	       "%s (ticket 5668)", rev, turn, line);
	SrvLiveApplyDll(before, s_dll, rev, turn, ctx);   // ticket 5670: the changed options' consumers
}

const Vp64Opt::Options& Dll(int* revision)
{
	if (!s_dllInit)
	{
		s_dll = s_options;
		s_dllInit = true;
	}
	if (revision) *revision = s_dllRev;
	return s_dll;
}

void TestHookAtTurn(int turn)
{
	if (!s_hookParsed)
	{
		s_hookParsed = true;
		const std::string v = SrvCfgStr("options_live_test");
		if (v.empty())
		{
			s_hookFired = true;   // no hook: nothing to do, ever
			return;
		}
		const size_t colon = v.find(':');
		s_hookTurn = colon == std::string::npos ? -1 : atoi(v.substr(0, colon).c_str());
		s_hookSpec = colon == std::string::npos ? std::string() : v.substr(colon + 1);
		if (s_hookTurn < 0 || s_hookSpec.empty())
		{
			SrvLog("options: LOUD: TEST HOOK: options_live_test=%s is not <turn>:<Key>=<value>[,...]: ignored (ticket 5668)",
			       v.c_str());
			s_hookFired = true;
			return;
		}
		SrvLog("options: LOUD: TEST HOOK: options_live_test: at turn %d the next revision gets %s (ticket 5668)", s_hookTurn,
		       s_hookSpec.c_str());
	}
	if (s_hookFired || turn < s_hookTurn) return;
	s_hookFired = true;
	EnterCriticalSection(&s_live.cs);
	Vp64Opt::Options o = s_rxRev >= 0 ? s_rx : s_options;
	const int rev = s_rxRev + 1 > 1 ? s_rxRev + 1 : 1;
	LeaveCriticalSection(&s_live.cs);
	size_t at = 0;
	while (at < s_hookSpec.size())
	{
		size_t end = s_hookSpec.find(',', at);
		if (end == std::string::npos) end = s_hookSpec.size();
		const std::string kv = s_hookSpec.substr(at, end - at);
		at = end + 1;
		const size_t eq = kv.find('=');
		const std::string k = kv.substr(0, eq == std::string::npos ? kv.size() : eq);
		const Vp64Opt::Id id = Vp64Opt::FindKey(k.c_str(), k.size());
		if (eq == std::string::npos || id >= Vp64Opt::kCount)
		{
			SrvLog("options: LOUD: TEST HOOK: options_live_test: '%s' is not <Key>=<value> of a whole-number option: left "
			       "out (ticket 5668)", kv.c_str());
			continue;
		}
		o.value[id] = atoi(kv.c_str() + eq + 1);   // out of range: the decode keeps the value before and says so
		o.fromFile[id] = 1;
	}
	unsigned char buf[Vp64Opt::kLiveMsgMax];
	const size_t n = Vp64Opt::EncodeLive(o, (unsigned)rev, buf, sizeof(buf));
	SrvLog("options: LOUD: TEST HOOK: options_live_test: turn %d: revision %d made as a message of %zu bytes (ticket 5668)",
	       turn, rev, n);
	OnMessage(buf, n, "the test hook options_live_test");
}
}  // namespace SrvLiveOptions
